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


void ProcessManager::start_process(){
    set_state(PState::STARTING, "starting process");
    publish_if_changed();
    runner_->start(params_.command);
    ++run_id;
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


} // namespace process_manager