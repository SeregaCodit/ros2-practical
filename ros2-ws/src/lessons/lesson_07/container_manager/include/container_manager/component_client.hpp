#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <rclcpp/rclcpp.hpp>

#include <composition_interfaces/srv/load_node.hpp>
#include <composition_interfaces/srv/unload_node.hpp>
#include <composition_interfaces/srv/list_nodes.hpp>

#include "container_manager/component_spec.hpp"


namespace container_manager {

class ComponentClient final
{
public:
    using Clock = std::chrono::steady_clock;
    using Load = composition_interfaces::srv::LoadNode;
    using Unload = composition_interfaces::srv::UnloadNode;
    using List = composition_interfaces::srv::ListNodes;

    enum class Operation
    {
        LOAD,
        UNLOAD,
        LIST
    };

    struct Entry
    {
        uint64_t id;
        std::string name;
        
        bool operator==(const Entry &) const = default;
    };

    struct Result
    {
        Operation operation;

        bool success{false};
        std::string error_msg{};

        std::optional<Entry> loaded{};
        std::vector<Entry> inventory{};
    };

    ComponentClient(
        rclcpp::Node & node,
        const std::string & container_name
    );

    bool ready();
    bool busy();
    bool timed_out(std::chrono::milliseconds timeout);

    void load(const ComponentSpec & spec);
    void unload(uint64_t id);
    void list();

    std::optional<Result> poll();

private:
    using LoadFuture = rclcpp::Client<Load>::FutureAndRequestId;
    using UnloadFuture = rclcpp::Client<Unload>::FutureAndRequestId;
    using ListFuture = rclcpp::Client<List>::FutureAndRequestId;

    using Pending = std::variant<
        std::monostate,
        LoadFuture,
        UnloadFuture,
        ListFuture
    >;

    void ensure_idle();

    rclcpp::Client<Load>::SharedPtr load_client_;
    rclcpp::Client<Unload>::SharedPtr unload_client_;
    rclcpp::Client<List>::SharedPtr list_client_;

    Pending pending_;
    Clock::time_point started_at_{};
};

}