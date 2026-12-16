#include "container_manager/container_manager.hpp"
#include "container_manager/component_manifest.hpp"

#include <algorithm>
#include <functional>
#include <stdexcept>

#include <course_utils/module_01/robot_qos.hpp>


namespace container_manager {

ContainerManager::ContainerManager(
    const rclcpp::NodeOptions & options
)
    : rclcpp::Node("container_manager", options)
{
    param_listener_ = std::make_shared<ParamListener>(
        get_node_parameters_interface()
    );

    params_ = param_listener_->get_params();

    if (auto error_text = params_valid(); error_text.has_value()){
        throw std::invalid_argument(*error_text);
    }

    components_ = ComponentManifest::from_yaml(
        params_.manifest_file
    );

    client_ = std::make_unique<ComponentClient>(
        *this,
        params_.container_name
    );

    trigger_sub_ = create_subscription<Trigger>(
        "~/trigger",
        robot_qos::state_adapter_qos(),
        std::bind(&ContainerManager::on_trigger, this, std::placeholders::_1)
    );

    state_pub_ = create_publisher<State>(
        "~/state",
        robot_qos::container_manager_qos()
    );

    poll_timer_ = create_wall_timer(
        std::chrono::milliseconds(params_.poll_period_ms),
        std::bind(&ContainerManager::on_tick, this)
    );

    RCLCPP_INFO(
        get_logger(),
        "INITIALIZED!\n"
        "container_name: %s\n"
        "Manifest file: %s",
        params_.container_name.c_str(),
        params_.manifest_file.c_str()
    );
}

std::optional<std::string> ContainerManager::params_valid()
{

    if (params_.control_timeout_ms <=
        params_.poll_period_ms
    ){
        return "Control timeout must exceed poll period";

    }

    if (
        params_.container_name.empty() ||
        params_.container_name.front() != '/' ||
        params_.container_name.back() == '/'
    ) {
        return "Container name must be an absolute node name";
    }

    return std::nullopt;
}


void ContainerManager::on_trigger(const Trigger & msg)
{
    requested_running_ = msg.data;
    last_command_time_ = Clock::now();
}


void ContainerManager::set_state(
    uint8_t state,
    const std::string & message
){
    state_ = state;
    message_ = message;
}


void ContainerManager::set_error(
    const std::string & message
)
{
    set_state(State::ERROR, message);

    RCLCPP_ERROR(
        get_logger(),
        "%s",
        message.c_str()
    );
}


void ContainerManager::start_loading(){
    ++run_id_;

    set_state(
        State::STARTING,
        "Loading components"
    );
}


bool ContainerManager::all_loaded()
{
    if (owned_.size() != components_.size()){
        return false;
    }

    for (std::size_t i = 0; i < owned_.size(); ++i)
    {
        if (owned_[i].name != components_[i].full_node_name()){
            return false;
        }
    }

    return true;
}


bool ContainerManager::inventory_matches()
{
    if (
        !inventory_valid_ ||
        inventory_dirty_ ||
        inventory_.size() != owned_.size()
    ){
        return false;
    }

    for (const auto & entry : owned_){
        if (
            std::find(
                inventory_.begin(),
                inventory_.end(),
                entry
            ) == inventory_.end()
        ){
            return false;
        }
    }

    return true;
}


void ContainerManager::load_next()
{
    if (owned_.size() >= components_.size()){
        return;
    }

    client_->load(
        components_.at(owned_.size())
    );

    inventory_dirty_ = true;
    inventory_valid_ = false;
}


void ContainerManager::unload_next()
{
    if (owned_.empty()){
        return;
    }

    const auto id = owned_.back().id;
    // debug
    RCLCPP_INFO(
        get_logger(),
        "Unloading component: %s, id=%llu",
        owned_.back().name.c_str(),
        static_cast<unsigned long long>(id)
    );
    client_->unload(id);

    unloading_id_ = id;
    inventory_dirty_ = true;
    inventory_valid_ = false;

}


void ContainerManager::request_inventory()
{
    client_->list();
}


void ContainerManager::handle_result(
    const Result & result
){
    using Operation = ComponentClient::Operation;

    switch (result.operation){
        case Operation::LOAD:
        {
            inventory_dirty_ = true;
            inventory_valid_ = false;

            if (!result.success || !result.loaded) {
                set_error("Load failed " + result.error_msg);
                return;
            }

            const auto index = owned_.size();
            owned_.push_back(*result.loaded);

            if (
                index >= components_.size() ||
                result.loaded->name != components_[index].full_node_name()
            ){
                set_error("Unexpected loaded component name");
            }

            break;
        }
        case Operation::UNLOAD:
        {
            inventory_dirty_ = true;
            inventory_valid_ = false;

            const auto id = unloading_id_;
            unloading_id_.reset();
            //debug
            RCLCPP_INFO(
                get_logger(),
                "Unload response: success=%s",
                result.success ? "true" : "false"
            );

            if (!result.success || !id){
                set_error("Unload_failed: " + result.error_msg);
                return;
            }

            std::erase_if(
                owned_,
                [id](const Entry & entry) {
                    return entry.id == *id;
                }
            );

            
            break;
        }
        case Operation::LIST:
        {
            if (!result.success){
                inventory_valid_ = false;

                set_error("List failed " + result.error_msg);
                return;
            }

            inventory_ = result.inventory;

            inventory_valid_ = true;
            inventory_dirty_ = false;

            last_inventory_time_ = Clock::now();

            // Remove ownership records for components
            // no longer present in the container.

            const auto previous_size = owned_.size();

            std::erase_if(
                owned_,
                [this](const Entry & entry) {
                    return std::find(
                        inventory_.begin(),
                        inventory_.end(),
                        entry
                    ) == inventory_.end();
                }
            );

            if (owned_.size() != previous_size) {
                set_error(
                    "Managed component disappeared"
                );
            }

            if (!inventory_matches()) {
                set_error(
                    "Unexpected container inventory"
                );
            }

            break;
        }
    }
}


void ContainerManager::tick()
{
    // 1. Complete the current asynchronous operation.
    if (client_->busy()) {
        if (auto result = client_->poll()) {
            timeout_reported_ = false;
            handle_result(*result);

        } else {
            const auto timeout =
                std::chrono::milliseconds(
                    params_.operation_timeout_ms
                );

            if (
                client_->timed_out(timeout) &&
                !timeout_reported_
            ) {
                timeout_reported_ = true;
                inventory_valid_ = false;

                set_error(
                    "Operation timeout; awaiting late response"
                );
            }

            return;
        }
    }

    // 2. Never start an operation on unavailable services.
    if (!client_->ready()) {
        inventory_valid_ = false;
        inventory_dirty_ = true;

        if (
            state_ == State::RUNNING ||
            state_ == State::STARTING ||
            state_ == State::STOPPING
        ) {
            set_error("Container unavailable");
        }

        return;
    }

    // 3. Reconcile after every mutation and before recovery.
    if (inventory_dirty_ || !inventory_valid_) {
        request_inventory();
        return;
    }

    // 4. Periodic inventory verification.
    if (
        Clock::now() - last_inventory_time_ >=
        std::chrono::milliseconds(
            params_.inventory_period_ms
        )
    ) {
        request_inventory();
        return;
    }

    // 5. Do not operate on unknown components.
    if (!inventory_matches()) {
        if (state_ != State::ERROR) {
            set_error("Container ownership mismatch");
        }

        return;
    }

    // 6. Reconcile desired and observed state.
    switch (state_) {
        case State::UNKNOWN:
        {
            if (inventory_.empty()) {
                set_state(
                    State::STOPPED,
                    "Empty container verified"
                );
            } else {
                set_error(
                    "Container is not empty at startup"
                );
            }

            break;
        }

        case State::STOPPED:
        {
            if (desired_running_) {
                start_loading();
            }

            break;
        }

        case State::STARTING:
        {
            if (!desired_running_) {
                set_state(
                    State::STOPPING,
                    "Stop requested during loading"
                );

            } else if (all_loaded()) {
                set_state(
                    State::RUNNING,
                    "All components loaded"
                );

            } else {
                load_next();
            }

            break;
        }

        case State::RUNNING:
        {
            if (!desired_running_) {
                set_state(
                    State::STOPPING,
                    control_valid_
                        ? "Stop requested"
                        : "Control timeout"
                );
            }

            break;
        }

        case State::STOPPING:
        {
            if (!owned_.empty()) {
                unload_next();

            } else if (inventory_.empty()) {
                set_state(
                    State::STOPPED,
                    "All components unloaded"
                );
            }

            break;
        }

        case State::ERROR:
        {
            // Best-effort rollback.
            if (!owned_.empty()) {
                unload_next();

            } else if (
                inventory_.empty() &&
                control_valid_ &&
                !requested_running_
            ) {
                set_state(
                    State::STOPPED,
                    "Error acknowledged"
                );
            }

            break;
        }

        default:
            throw std::logic_error(
                "Invalid ContainerManager state"
            );
    }
}

void ContainerManager::on_tick()
{
    const auto now = Clock::now();

    control_valid_ =
        last_command_time_.has_value() &&
        now - *last_command_time_ < 
            std::chrono::milliseconds(
                params_.control_timeout_ms
            );

    desired_running_ =
        control_valid_ && requested_running_;

    try {
        tick();

    } catch (const std::exception & ex) {
        inventory_valid_ = false;
        inventory_dirty_ = true;

        set_error(ex.what());
    }

    publish_if_changed();
}

void ContainerManager::publish_if_changed()
{
    State msg;

    msg.container_name = params_.container_name;
    msg.state = state_;

    msg.desired_running = desired_running_;
    msg.control_valid = control_valid_;

    msg.run_id = run_id_;

    msg.expected_components =
        static_cast<uint32_t>(components_.size());

    msg.inventory_valid = inventory_valid_;

    for (const auto & entry : inventory_) {
        msg.loaded_nodes.push_back(entry.name);
        msg.component_ids.push_back(entry.id);
    }

    msg.message = message_;

    if (last_published_state_) {
        msg.stamp = last_published_state_->stamp;
        msg.revision = last_published_state_->revision;

        if (msg == *last_published_state_) {
            return;
        }
    }

    msg.stamp = now();
    msg.revision = ++revision_;

    state_pub_->publish(msg);

    last_published_state_ = msg;
}


} // namespace container_manager