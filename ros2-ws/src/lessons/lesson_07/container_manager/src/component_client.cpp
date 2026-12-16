#include "container_manager/component_client.hpp"

#include <future>
#include <stdexcept>

namespace container_manager {

using namespace std::chrono_literals;

ComponentClient::ComponentClient(
    rclcpp::Node & node,
    const std::string & container_name
){
    // https://github.com/ros2/rclcpp/blob/lyrical/rclcpp_components/src/component_manager.cpp?utm_source=chatgpt.com
    const auto prefix = container_name + "/_container/";

    load_client_ = node.create_client<Load>(prefix + "load_node");
    unload_client_ = node.create_client<Unload>(prefix + "unload_node");
    list_client_ = node.create_client<List>(prefix + "list_nodes");
}


bool ComponentClient::ready()
{
    return
        load_client_->service_is_ready() &&
        unload_client_->service_is_ready() &&
        list_client_->service_is_ready();
}


bool ComponentClient::busy()
{
    return !std::holds_alternative<std::monostate>(pending_);
}


void ComponentClient::ensure_idle()
{
    if (busy()){
        throw std::logic_error(
            "Another component operation is pending"
        );
    }
}


bool ComponentClient::timed_out(
    std::chrono::milliseconds timeout
){
    return
        busy() &&
        Clock::now() - started_at_ >= timeout;
}


void ComponentClient::load(const ComponentSpec & spec){
    ensure_idle();

    auto request = std::make_shared<Load::Request>();
    // ros2 interface show composition_interfaces/srv/LoadNode 
    request->package_name = spec.package_name;
    request->plugin_name = spec.plugin_name;
    request->node_name = spec.node_name;
    request->node_namespace = spec.node_namespace;

    request->remap_rules = spec.remap_rules;
    request->parameters = spec.parameters;
    request->extra_arguments = spec.extra_arguments;

    pending_.emplace<LoadFuture>(
        load_client_->async_send_request(request)
    );

    started_at_ = Clock::now();
}


void ComponentClient::unload(uint64_t id)
{
    ensure_idle();
    auto request = std::make_shared<Unload::Request>();

    request->unique_id = id;

    pending_.emplace<UnloadFuture>(
        unload_client_->async_send_request(request)
    );

    started_at_ = Clock::now();
}


void ComponentClient::list()
{
    ensure_idle();

    auto request = std::make_shared<List::Request>();

    pending_.emplace<ListFuture>(
        list_client_->async_send_request(request)
    );

    started_at_ = Clock::now();
}


std::optional<ComponentClient::Result>
ComponentClient::poll()
{
    // LOAD 
    if (auto * future = std::get_if<LoadFuture>(&pending_)){
        if (future->wait_for(0ms) != std::future_status::ready){
            return std::nullopt;
        }

        Result result{Operation::LOAD};

        try {
            const auto response = future->get();

            result.success = response->success;
            result.error_msg = response->error_message;

            if (response->success) {
                result.loaded = Entry{
                    response->unique_id,
                    response->full_node_name
                };
            }
        } catch (const std::exception & ex) {
            result.error_msg = ex.what();
        }

        pending_.emplace<std::monostate>();
        return result;
    }

    // UNLOAD
    if (auto * future = std::get_if<UnloadFuture>(&pending_)){
        if (future->wait_for(0ms) != std::future_status::ready){
            return std::nullopt;
        }

        Result result(Operation::UNLOAD);

        try {
            const auto response = future->get();

            result.success = response->success;
            result.error_msg = response->error_message;
        
        } catch (const std::exception & ex) {
            result.error_msg = ex.what();
        } 

        pending_.emplace<std::monostate>();
        return result;
    }

    // LIST
    if (auto * future = std::get_if<ListFuture>(&pending_)){
        if (future->wait_for(0ms) != std::future_status::ready){
            return std::nullopt;
        }

        Result result(Operation::LIST);

        try {
            const auto response = future->get();

            if(
                response->unique_ids.size() !=
                response->full_node_names.size()
            ){
                throw std::runtime_error(
                    "Invalid list nodes response"
                );
            }

            for (std::size_t i = 0; i < response->unique_ids.size(); ++i){
                result.inventory.push_back(
                    {response->unique_ids[i], response->full_node_names[i]}
                );
            }

            result.success = true;
            
        } catch (const std::exception & ex) {
            result.error_msg = ex.what();
        } 

        pending_.emplace<std::monostate>();
        return result;
    }
    return std::nullopt;
}

} // namespace component_manager