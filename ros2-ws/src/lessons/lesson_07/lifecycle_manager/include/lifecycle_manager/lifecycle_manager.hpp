#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <rclcpp/rclcpp.hpp>

#include <std_msgs/msg/bool.hpp>

#include <system_interfaces/msg/aggregated_lifecycle_state.hpp>

#include "lifecycle_manager/lifecycle_client.hpp"
#include "lifecycle_manager/lifecycle_manager_params.hpp"


namespace lifecycle_manager {

class LifecycleManager final : public rclcpp::Node
{
public:
    explicit LifecycleManager(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

private:
    using Clock = std::chrono::steady_clock;

    using Trigger = std_msgs::msg::Bool;

    using State = system_interfaces::msg::AggregatedLifecycleState;

    using Client = LifecycleClient;

    using Operation = Client::Operation;
    using Result = Client::Result;

    using LifecycleState = Client::LifecycleState;
    using Transition = Client::Transition;

    using ParamListener = lifecycle_manager_parameters::ParamListener;

    using Params = lifecycle_manager_parameters::Params;

    struct PendingTransition
    {
        Client * client;

        std::uint8_t transition_id;
        std::uint8_t expected_state;
    };

    std::optional<std::string> params_valid() const;

    void on_trigger(const Trigger & msg);

    void on_tick();

    void on_client_result(
        Client & client,
        Operation operation,
        Result result
    );

    void refresh_states();

    void update_control();

    void reconcile();

    void start_transition(
        Client & client,
        std::uint8_t transition_id,
        std::uint8_t expected_state
    );

    void deactivate_next();

    void set_fault(
        const std::string & error
    );

    void set_manager_state(
        std::uint8_t state
    );

    void publish_state();

    bool all_observed() const;

    bool all_reachable() const;

    bool any_active() const;

    bool all_active() const;

    std::shared_ptr<ParamListener> param_listener_;

    Params params_;

    std::vector<std::unique_ptr<Client>> clients_;

    rclcpp::Subscription<Trigger>::SharedPtr trigger_sub_;

    rclcpp::Publisher<State>::SharedPtr state_pub_;

    rclcpp::TimerBase::SharedPtr poll_timer_;

    std::optional<PendingTransition> pending_transition_;

    std::optional<Clock::time_point> last_trigger_time_;

    Clock::time_point next_state_check_{};

    Clock::time_point retry_after_{};

    std::uint8_t manager_state_{
        State::INITIALIZING
    };

    bool desired_active_{false};

    bool control_valid_{false};

    bool fault_latched_{false};

    bool refreshing_{false};

    bool refresh_requested_{true};

    std::string last_error_;
};

} // namespace lifecycle_manager