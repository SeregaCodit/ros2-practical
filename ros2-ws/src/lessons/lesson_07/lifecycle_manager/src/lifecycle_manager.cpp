#include "lifecycle_manager/lifecycle_manager.hpp"

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <unordered_set>

#include <course_utils/module_01/robot_qos.hpp>


namespace lifecycle_manager {

using namespace std::chrono_literals;


LifecycleManager::LifecycleManager(
    const rclcpp::NodeOptions & options
)
    : rclcpp::Node("lifecycle_manager", options)
{
    param_listener_ =
        std::make_shared<ParamListener>(
            get_node_parameters_interface()
        );

    params_ = param_listener_->get_params();

    if (auto error = params_valid(); error.has_value()) {
        throw std::invalid_argument(*error);
    }

    const auto timeout =
        std::chrono::milliseconds(
            params_.operation_timeout_ms
        );

    clients_.reserve(
        params_.managed_nodes.size()
    );

    for (const auto & name : params_.managed_nodes) {
        clients_.push_back(
            std::make_unique<Client>(
                *this,
                name,
                timeout,
                [this](
                    Client & client,
                    Operation operation,
                    Result result
                ) {
                    on_client_result(
                        client,
                        operation,
                        result
                    );
                }
            )
        );

        RCLCPP_INFO(
            get_logger(),
            "Managing lifecycle node: %s",
            name.c_str()
        );
    }

    trigger_sub_ =
        create_subscription<Trigger>(
            "~/trigger",
            robot_qos::state_adapter_qos(),
            std::bind(
                &LifecycleManager::on_trigger,
                this,
                std::placeholders::_1
            )
        );

    state_pub_ =
        create_publisher<State>(
            "~/state",
            robot_qos::aggregated_lifecycle_qos()
        );

    poll_timer_ = create_wall_timer(
        std::chrono::milliseconds(
            params_.poll_period_ms
        ),
        std::bind(
            &LifecycleManager::on_tick,
            this
        )
    );

    publish_state();

    RCLCPP_INFO(
        get_logger(),
        "LifecycleManager initialized. "
        "Managed nodes: %zu, autoconfigure: %s",
        clients_.size(),
        params_.autoconfigure ? "true" : "false"
    );
}


std::optional<std::string>
LifecycleManager::params_valid() const
{
    if (params_.managed_nodes.empty()) {
        return "Managed nodes list cannot be empty";
    }

    if (
        params_.control_timeout_ms <=
        params_.poll_period_ms
    ) {
        return "Control timeout must exceed poll period";
    }

    if (
        params_.operation_timeout_ms <=
        params_.poll_period_ms
    ) {
        return "Operation timeout must exceed poll period";
    }

    if (
        params_.state_check_period_ms <
        params_.poll_period_ms
    ) {
        return "State check period must be "
               "greater than or equal to poll period";
    }

    std::unordered_set<std::string> names;

    for (const auto & name : params_.managed_nodes) {
        if (
            name.size() < 2 ||
            name.front() != '/' ||
            name.back() == '/'
        ) {
            return "Expected fully qualified node name: "
                + name;
        }

        if (!names.insert(name).second) {
            return "Duplicate managed node: " + name;
        }

        if (name == get_fully_qualified_name()) {
            return "Manager cannot manage itself";
        }
    }

    return std::nullopt;
}


void LifecycleManager::on_trigger(
    const Trigger & msg
)
{
    const bool changed =
        !control_valid_ ||
        desired_active_ != msg.data;

    last_trigger_time_ = Clock::now();

    control_valid_ = true;

    desired_active_ = msg.data;

    if (
        !msg.data &&
        fault_latched_ &&
        !pending_transition_ &&
        !any_active() &&
        all_reachable()
    ) {
        fault_latched_ = false;

        last_error_.clear();

        refresh_requested_ = true;

        RCLCPP_INFO(
            get_logger(),
            "Lifecycle fault acknowledged"
        );
    }

    if (changed) {
        RCLCPP_INFO(
            get_logger(),
            "Desired active: %s",
            desired_active_ ? "true" : "false"
        );

        publish_state();
    }

    reconcile();
}


void LifecycleManager::update_control()
{
    if (!last_trigger_time_) {
        return;
    }

    const auto elapsed =
        Clock::now() - *last_trigger_time_;

    const auto timeout =
        std::chrono::milliseconds(
            params_.control_timeout_ms
        );

    if (
        control_valid_ &&
        elapsed >= timeout
    ) {
        control_valid_ = false;

        desired_active_ = false;

        RCLCPP_WARN(
            get_logger(),
            "Control timeout. "
            "Deactivating managed nodes"
        );

        publish_state();
    }
}


bool LifecycleManager::all_observed() const
{
    return std::all_of(
        clients_.begin(),
        clients_.end(),
        [](const auto & client) {
            return client->observed();
        }
    );
}


bool LifecycleManager::all_reachable() const
{
    return std::all_of(
        clients_.begin(),
        clients_.end(),
        [](const auto & client) {
            return client->state().reachable;
        }
    );
}


bool LifecycleManager::any_active() const
{
    return std::any_of(
        clients_.begin(),
        clients_.end(),
        [](const auto & client) {
            return
                client->state().reachable &&
                client->state().state.id ==
                    LifecycleState::PRIMARY_STATE_ACTIVE;
        }
    );
}


bool LifecycleManager::all_active() const
{
    return std::all_of(
        clients_.begin(),
        clients_.end(),
        [](const auto & client) {
            return
                client->state().reachable &&
                client->state().state.id ==
                    LifecycleState::PRIMARY_STATE_ACTIVE;
        }
    );
}


void LifecycleManager::refresh_states()
{
    if (pending_transition_) {
        return;
    }

    refreshing_ = true;

    refresh_requested_ = false;

    next_state_check_ =
        Clock::now() +
        std::chrono::milliseconds(
            params_.state_check_period_ms
        );

    for (auto & client : clients_) {
        if (!client->busy()) {
            client->request_state();
        }
    }

    refreshing_ = false;
}


void LifecycleManager::on_tick()
{
    update_control();

    for (auto & client : clients_) {
        client->check_timeout();
    }

    const auto now = Clock::now();

    if (
        refresh_requested_ ||
        now >= next_state_check_
    ) {
        refresh_states();

        publish_state();
    }

    reconcile();
}


void LifecycleManager::start_transition(
    Client & client,
    std::uint8_t transition_id,
    std::uint8_t expected_state
)
{
    if (
        pending_transition_ ||
        client.busy()
    ) {
        return;
    }

    pending_transition_ = PendingTransition{
        &client,
        transition_id,
        expected_state
    };

    RCLCPP_INFO(
        get_logger(),
        "Request transition %u for %s",
        static_cast<unsigned>(transition_id),
        client.node_name().c_str()
    );

    client.change_state(transition_id);
}


void LifecycleManager::on_client_result(
    Client & client,
    Operation operation,
    Result result
)
{
    if (operation == Operation::CHANGE_STATE) {
        if (
            !pending_transition_ ||
            pending_transition_->client != &client
        ) {
            return;
        }

        if (result != Result::SUCCESS) {
            pending_transition_.reset();

            set_fault(
                "ChangeState failed for " +
                client.node_name()
            );

            refresh_requested_ = true;

            return;
        }

        client.request_state();

        return;
    }

    if (
        pending_transition_ &&
        pending_transition_->client == &client
    ) {
        const auto expected =
            pending_transition_->expected_state;

        pending_transition_.reset();

        if (
            result != Result::SUCCESS ||
            client.state().state.id != expected
        ) {
            set_fault(
                "Unexpected lifecycle state for " +
                client.node_name()
            );

            refresh_requested_ = true;

            return;
        }

        RCLCPP_INFO(
            get_logger(),
            "Transition confirmed: %s -> %s",
            client.node_name().c_str(),
            client.state().state.label.c_str()
        );
    }

    if (refreshing_) {
        return;
    }

    publish_state();

    reconcile();
}


void LifecycleManager::reconcile()
{
    update_control();

    // if
    if (
        refreshing_ ||
        pending_transition_ ||
        refresh_requested_
    ) {
        return;
    }

    if (Clock::now() < retry_after_) {
        return;
    }

    if (!all_observed()) {
        set_manager_state(State::INITIALIZING);
        return;
    }

    if (fault_latched_) {
        if (any_active()) {
            deactivate_next();
        }
        else {
            set_manager_state(State::ERROR);
        }

        return;
    }

    if (!all_reachable()) {
        if (
            any_active() ||
            manager_state_ == State::ACTIVE ||
            manager_state_ == State::ACTIVATING
        ) {
            set_fault(
                "Managed lifecycle node unavailable"
            );
        }
        else {
            set_manager_state(State::INITIALIZING);
        }

        return;
    }

    if (!desired_active_ && any_active()) {
        deactivate_next();
        return;
    }

    for (const auto & client : clients_) {
        const auto id = client->state().state.id;

        if (
            id == LifecycleState::PRIMARY_STATE_FINALIZED
        ) {
            set_fault(
                "Finalized node: " +
                client->node_name()
            );

            return;
        }

        if (
            id != LifecycleState::PRIMARY_STATE_ACTIVE &&
            id != LifecycleState::PRIMARY_STATE_INACTIVE &&
            id != LifecycleState::PRIMARY_STATE_UNCONFIGURED
        ) {
            set_manager_state(State::INITIALIZING);

            return;
        }
    }

    if (
        params_.autoconfigure ||
        desired_active_
    ) {
        for (auto & client : clients_) {
            if (
                client->state().state.id ==
                LifecycleState::PRIMARY_STATE_UNCONFIGURED
            ) {
                if (any_active()) {
                    deactivate_next();
                    return;
                }

                set_manager_state(
                    State::CONFIGURING
                );

                start_transition(
                    *client,
                    Transition::TRANSITION_CONFIGURE,
                    LifecycleState::PRIMARY_STATE_INACTIVE
                );

                return;
            }
        }
    }

    if (!desired_active_) {
        set_manager_state(State::INACTIVE);

        return;
    }

    for (auto & client : clients_) {
        if (
            client->state().state.id ==
            LifecycleState::PRIMARY_STATE_INACTIVE
        ) {
            set_manager_state(State::ACTIVATING);

            start_transition(
                *client,
                Transition::TRANSITION_ACTIVATE,
                LifecycleState::PRIMARY_STATE_ACTIVE
            );

            return;
        }
    }

    if (all_active()) {
        set_manager_state(State::ACTIVE);
    }
}


void LifecycleManager::deactivate_next()
{
    for (
        auto it = clients_.rbegin();
        it != clients_.rend();
        ++it
    ) {
        auto & client = **it;

        if (!client.state().reachable) {
            continue;
        }

        if (
            client.state().state.id !=
            LifecycleState::PRIMARY_STATE_ACTIVE
        ) {
            continue;
        }

        if (client.busy()) {
            return;
        }

        set_manager_state(
            State::DEACTIVATING
        );

        start_transition(
            client,
            Transition::TRANSITION_DEACTIVATE,
            LifecycleState::PRIMARY_STATE_INACTIVE
        );

        return;
    }

    set_manager_state(
        fault_latched_
            ? State::ERROR
            : State::INACTIVE
    );
}


void LifecycleManager::set_fault(
    const std::string & error
)
{
    fault_latched_ = true;

    last_error_ = error;

    retry_after_ =
        Clock::now() +
        std::chrono::milliseconds(
            params_.state_check_period_ms
        );

    RCLCPP_ERROR(
        get_logger(),
        "%s",
        error.c_str()
    );

    set_manager_state(State::ERROR);

    publish_state();
}


void LifecycleManager::set_manager_state(
    std::uint8_t state
)
{
    if (manager_state_ == state) {
        return;
    }

    manager_state_ = state;

    RCLCPP_INFO(
        get_logger(),
        "Manager state: %u",
        static_cast<unsigned>(state)
    );

    publish_state();
}


void LifecycleManager::publish_state()
{
    State msg;

    msg.header.stamp = now();

    msg.manager_state = manager_state_;

    msg.desired_active = desired_active_;

    msg.control_valid = control_valid_;

    msg.last_error = last_error_;

    msg.nodes.reserve(clients_.size());

    for (const auto & client : clients_) {
        msg.nodes.push_back(
            client->state()
        );
    }

    state_pub_->publish(msg);
}

} // namespace lifecycle_manager