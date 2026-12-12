#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include <rclcpp/rclcpp.hpp>

#include <std_msgs/msg/bool.hpp>
#include <system_interfaces/msg/process_state.hpp>

#include "process_manager/process_father.hpp"
#include "process_manager/process_manager_params.hpp"


namespace process_manager {

class ProcessManager final : public rclcpp::Node
{

public:
    explicit ProcessManager(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

private:
    using PState = system_interfaces::msg::ProcessState;
    using Trigger = std_msgs::msg::Bool;
    using Clock = std::chrono::steady_clock;
    using Params = process_manager_parameters::Params;
    using ParamListener = process_manager_parameters::ParamListener;

    void on_trigger(const Trigger & msg);
    void start_process();
    void stop_process();
    void on_tick();
    void handle_exit(const ExitStatus & status);
    void set_state(
        std::uint8_t state,
        const std::string & message
    );

    void publish_if_changed();

    std::shared_ptr<ParamListener> param_listener_;
    Params params_;

    std::unique_ptr<ProcessFather> runner_;

    std::uint8_t state_{PState::STOPPED};
    bool desired_running_{false};
    bool requested_running_{false};
    bool control_valid_{false};

    std::optional<Clock::time_point> last_command_time_;
    std::optional<ExitStatus> exit_status_;
    std::optional<PState> last_published_state_;

    std::uint64_t revision_{0};
    std::uint64_t run_id_{0};

    std::string message_{"Waiting for control command"};

    rclcpp::Subscription<Trigger>::SharedPtr trigger_sub_;
    rclcpp::Publisher<PState>::SharedPtr process_state_pub_;
    rclcpp::TimerBase::SharedPtr poll_timer_;
};

} // namespace process_manager