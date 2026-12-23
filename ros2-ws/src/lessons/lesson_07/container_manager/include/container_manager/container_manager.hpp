#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/bool.hpp>
#include <system_interfaces/msg/container_state.hpp>

#include "container_manager/component_client.hpp"
#include "container_manager/component_spec.hpp"

#include "container_manager/container_manager_params.hpp"

namespace container_manager{

class ContainerManager final : public rclcpp::Node
{
public:
    explicit ContainerManager(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

private:
    using Clock = std::chrono::steady_clock;
    using Trigger = std_msgs::msg::Bool;
    using State = system_interfaces::msg::ContainerState;

    using ParamListener = container_manager_parameters::ParamListener;
    using Params = container_manager_parameters::Params;

    using Entry = ComponentClient::Entry;
    using Result = ComponentClient::Result;

    void on_trigger(const Trigger & msg);
    void on_tick();

    void tick();
    void handle_result(const Result & result);

    void start_loading();
    void load_next();
    void unload_next();
    void request_inventory();

    void set_error(const std::string & message);

    void set_state(
        uint8_t state,
        const std::string & message
    );

    void publish_if_changed();

    std::optional<std::string> params_valid();

    bool all_loaded();
    bool inventory_matches();

    std::shared_ptr<ParamListener> param_listener_;
    Params params_;

    std::unique_ptr<ComponentClient> client_;
    std::vector<ComponentSpec> components_;
    //cpmponents loaded by this manager
    std::vector<Entry> owned_;
    // Last observed inventory
    std::vector<Entry> inventory_;

    bool inventory_valid_{false};
    bool inventory_dirty_{true};

    bool requested_running_{false};
    bool desired_running_{false};
    bool control_valid_{false};

    bool timeout_reported_{false};

    std::optional<Clock::time_point> last_command_time_{};
    Clock::time_point last_inventory_time_{};

    std::optional<uint64_t> unloading_id_;

    uint8_t state_{State::UNKNOWN};

    uint64_t revision_{0};
    uint64_t run_id_{0};

    std::string message_{"Waiting for inventory"};

    std::optional<State> last_published_state_;

    rclcpp::Subscription<Trigger>::SharedPtr
        trigger_sub_;

    rclcpp::Publisher<State>::SharedPtr
        state_pub_;

    rclcpp::TimerBase::SharedPtr poll_timer_;

};

} // namespace container_manager