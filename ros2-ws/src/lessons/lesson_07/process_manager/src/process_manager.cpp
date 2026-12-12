#include "process_manager/process_manager.hpp"

#include <functional>

#include <course_utils/module_01/robot_qos.hpp>

namespace process_manager {

ProcessManager::ProcessManager(
    const rclcpp::NodeOptions & options
) : rclcpp::Node("process_manager", options)
{
    param_listener_ = std::make_shared<ParamListener>(
        get_node_parameters_interface()
    );

    params_ = param_listener_->get_params();

    if (params_.control_timeout_ms <= params_.poll_period_ms){
        throw std::invalid_argument(
            "Control timeout must exceed poll period"
        );
    }

    runner_ = std::make_unique<ProcessFather>(
        std::chrono::milliseconds(params_.sigint_timeout_ms),
        std::chrono::milliseconds(params_.sigterm_timeout_ms),
        std::chrono::milliseconds(params_.sigkill_timeout_ms)
    );

    trigger_sub_ = create_subscription<Trigger>(
        "~/trigger",
        robot_qos::state_adapter_qos(),
        std::bind(&ProcessManager::on_trigger, this, std::placeholders::_1)
    );

    process_state_pub_ = create_publisher<PState>(
        "~/process_state",
        robot_qos::process_manager_qos()
    );

    poll_timer_ = create_wall_timer(
        std::chrono::milliseconds(
            params_.poll_period_ms
        ),
        std::bind(&ProcessManager::on_tick, this)
    );

    publish_if_changed();

    RCLCPP_INFO(
        get_logger(),
        "ProcessManager intialized: %s",
        params_.process_name.c_str()
    );

}


void ProcessManager::on_trigger(const Trigger & msg){
    requested_running_ = msg.data;
    last_command_time_ = Clock::now();
}


void ProcessManager::set_state(
    std::uint8_t state,
    const std::string & message
){
    state_ = state;
    message_ = message;
}


void ProcessManager::publish_if_changed()
{
    PState msg;

    msg.process_name = params_.process_name;

    msg.state = state_;
    msg.desired_running = desired_running_;
    msg.control_valid = control_valid_;

    msg.run_id = run_id_;

    msg.pid = static_cast<std::int32_t>(
        runner_->pid()
    );

    msg.exit_status_valid =
        exit_status_.has_value();

    msg.exit_code =
        exit_status_ ? exit_status_->exit_code : -1;

    msg.term_signal =
        exit_status_ ? exit_status_->term_signal : 0;

    msg.message = message_;

    if (last_published_state_) {

        msg.stamp =
            last_published_state_->stamp;

        msg.revision =
            last_published_state_->revision;

        if (msg == *last_published_state_) {
            return;
        }
    }

    msg.stamp = this->now();
    msg.revision = ++revision_;

    process_state_pub_->publish(msg);

    last_published_state_ = msg;

    RCLCPP_INFO(
        get_logger(),
        "%s | state=%u | desired=%s | "
        "control_valid=%s | pid=%d",
        msg.process_name.c_str(),
        static_cast<unsigned>(msg.state),
        msg.desired_running ? "true" : "false",
        msg.control_valid ? "true" : "false",
        static_cast<int>(msg.pid)
    );
}


void ProcessManager::start_process(){
    set_state(PState::STARTING, "starting process");
    publish_if_changed();
    runner_->start(params_.command);
    ++run_id_;
    exit_status_.reset();
}


void ProcessManager::stop_process(){
    set_state(
        PState::STOPPING,
        control_valid_
            ? "stop requested"
            : "control command timeout"
    );

    runner_->request_stop();

}


void ProcessManager::handle_exit(
    const ExitStatus & status
){
    exit_status_ = status;

    if (state_ == PState::STOPPING) {
        set_state(
            PState::STOPPED,
            "Process stopped"
        );
    } else if (state_ != PState::ERROR){
        set_state(
            PState::ERROR,
            "Process exited unexpectedly"
        );
    }

    RCLCPP_INFO(
        get_logger(),
        "Process exited: code=%d, signal=%d",
        status.exit_code,
        status.term_signal
    );
}


void ProcessManager::on_tick()
{
    const auto now = Clock::now();

    control_valid_ = 
        last_command_time_.has_value() &&
        now - *last_command_time_ < std::chrono::milliseconds(
            params_.control_timeout_ms
        );

    desired_running_ = control_valid_ && requested_running_;
    
    // check current state
    try {
        if (const auto status = runner_->poll()){
            handle_exit(*status);
            publish_if_changed();
        }
        
        
        switch (state_) {
            case PState::STOPPED:
                if (desired_running_){
                    start_process();
                }
                break;
            
            case PState::STARTING:
                if (!desired_running_){
                    stop_process();
                } else if (runner_->has_child()){
                    set_state(
                        PState::RUNNING,
                        "Process running"
                    );
                }
                break;
            
            case PState::RUNNING:
                if (!desired_running_){
                    stop_process();
                }
                break;

            case PState::STOPPING:
                // ProcessFather::poll() executes escalation and exit detection
                break;

            case PState::ERROR:

                if (runner_->has_child()) {

                    runner_->request_stop();

                } else if (
                    control_valid_ &&
                    !requested_running_ &&
                    !runner_->ownership_lost()
                ) {

                    set_state(
                        PState::STOPPED,
                        "Error acknowledged"
                    );
                }

                break;

            default:

                throw std::logic_error(
                    "Invalid ProcessManager state"
                );
        }

    } catch (const std::exception & ex) {

        set_state(
            PState::ERROR,
            ex.what()
        );

        RCLCPP_ERROR_THROTTLE(
            get_logger(),
            *get_clock(),
            2000,
            "Process supervision error: %s",
            ex.what()
        );

        // Best-effort cleanup after the error
        if (runner_->has_child()) {
            try {
                runner_->request_stop();
            } catch (const std::exception & stop_ex) {

                RCLCPP_ERROR_THROTTLE(
                    get_logger(),
                    *get_clock(),
                    2000,
                    "Stop request failed: %s",
                    stop_ex.what()
                );
            }
        }
    }

    publish_if_changed();
}

} // namespace process_manager