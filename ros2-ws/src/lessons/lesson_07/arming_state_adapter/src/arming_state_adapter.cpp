#include "arming_state_adapter/arming_state_adapter.hpp"

#include <functional>

#include <course_utils/module_01/robot_qos.hpp>

namespace arming_state_adapter
{

ArmingStateAdapter::ArmingStateAdapter(
    const rclcpp::NodeOptions & options
) : Node("arming_state_adapter", options)
{
    param_listener_ = std::make_shared<ParamListener>(
        get_node_parameters_interface()
    );

    auto params = param_listener_->get_params();
    const auto trigger_pub_ms = static_cast<int>(params.trigger_pub_ms);

    arming_state_sub_ = create_subscription<ArmingState>(
        "arming_state",
        robot_qos::arming_state_qos(),
        std::bind(
            &ArmingStateAdapter::on_arming_state, this, std::placeholders::_1
        )
    );

    trigger_pub_ = create_publisher<Trigger>(
        "trigger",
        robot_qos::state_adapter_qos()
    );

    trigger_timer_ = create_wall_timer(
        std::chrono::milliseconds(trigger_pub_ms),
        std::bind(
            &ArmingStateAdapter::publish_trigger, this
        )
    );

    RCLCPP_INFO(
        get_logger(),
        "ArmingStateAdapter initialiszed: "
        "trigger_pub_ms: %d",
        trigger_pub_ms
    );
}


void ArmingStateAdapter::publish_trigger(){
    Trigger msg;
    msg.data = trigger_;
    trigger_pub_->publish(msg);
}


void ArmingStateAdapter::on_arming_state(
    const ArmingState & msg
){
    trigger_ = msg.state == ArmingState::ARMED;
    publish_trigger();
}

} // namespace arming_state_adapter