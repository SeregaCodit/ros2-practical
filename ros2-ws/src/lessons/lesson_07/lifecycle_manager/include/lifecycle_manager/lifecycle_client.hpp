#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <rclcpp/rclcpp.hpp>

#include <lifecycle_msgs/msg/state.hpp>
#include <lifecycle_msgs/msg/transition.hpp>

#include <lifecycle_msgs/srv/get_state.hpp>
#include <lifecycle_msgs/srv/change_state.hpp>

#include <system_interfaces/msg/managed_lifecycle_node_state.hpp>


namespace lifecycle_manager {

class LifecycleClient final
{
public:
    using Clock = std::chrono::steady_clock;

    using ManagedState = system_interfaces::msg::ManagedLifecycleNodeState;
    using LifecycleState = lifecycle_msgs::msg::State;
    using Transition = lifecycle_msgs::msg::Transition;
    using GetState = lifecycle_msgs::srv::GetState;
    using ChangeState = lifecycle_msgs::srv::ChangeState;

    using GetStateClient = rclcpp::Client<GetState>;
    using ChangeStateClient = rclcpp::Client<ChangeState>;

    enum class Operation
    {
        GET_STATE,
        CHANGE_STATE
    };

    enum class Result
    {
        SUCCESS,
        REJECTED,
        UNAVAILABLE,
        TIMEOUT,
        ERROR
    };

    using CompletionCallback =
        std::function<void(
            LifecycleClient &,
            Operation,
            Result
        )>;

    LifecycleClient(
        rclcpp::Node & node,
        std::string node_name,
        std::chrono::milliseconds timeout,
        CompletionCallback callback
    );

    void request_state();

    void change_state(
        std::uint8_t transition_id
    );

    void check_timeout();

    bool busy() const;

    bool observed() const;

    const ManagedState & state() const;

    const std::string & node_name() const;

private:
    void finish(
        Operation operation,
        Result result
    );

    void on_get_state(
        GetStateClient::SharedFuture future,
        std::uint64_t generation
    );

    void on_change_state(
        ChangeStateClient::SharedFuture future,
        std::uint64_t generation
    );

    ManagedState state_;

    rclcpp::Logger logger_;

    rclcpp::Clock::SharedPtr ros_clock_;

    GetStateClient::SharedPtr get_state_client_;

    ChangeStateClient::SharedPtr change_state_client_;

    std::chrono::milliseconds timeout_;

    CompletionCallback callback_;

    std::optional<Operation> pending_operation_;

    std::int64_t request_id_{0};

    std::uint64_t generation_{0};

    Clock::time_point deadline_{};

    bool observed_{false};
};

} // namespace lifecycle_manager