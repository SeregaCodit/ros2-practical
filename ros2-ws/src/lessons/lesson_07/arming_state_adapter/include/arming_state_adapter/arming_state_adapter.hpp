#pragma once

#include <chrono>
#include <memory>

#include <rclcpp/rclcpp.hpp>

#include <std_msgs/msg/bool.hpp>
#include <system_interfaces/msg/arming_state.hpp>
#include "arming_state_adapter/arming_state_adapter_params.hpp"



namespace arming_state_adapter{

class ArmingStateAdapter final : public rclcpp::Node
{
public:
    explicit ArmingStateAdapter(
        const rclcpp::NodeOptions & options = 
            rclcpp::NodeOptions()
    );
private:
    using Trigger = std_msgs::msg::Bool;
    using ArmingState = system_interfaces::msg::ArmingState;
    // using Params = adapter_parameters::Params;
    using ParamListener = adapter_parameters::ParamListener;

    rclcpp::Subscription<ArmingState>::SharedPtr arming_state_sub_;
    rclcpp::Publisher<Trigger>::SharedPtr trigger_pub_;
    rclcpp::TimerBase::SharedPtr trigger_timer_;

    std::shared_ptr<ParamListener> param_listener_;

    void on_arming_state(const ArmingState msg);
    void on_liveliness_changed(rclcpp::QOSLivelinessChangedInfo & info);
    void publish_trigger();

    bool trigger_{false};


};

} // namespace arming_state_adapter