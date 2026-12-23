#pragma once

#include <string>
#include <vector>

#include <rcl_interfaces/msg/parameter.hpp>


namespace container_manager {

struct ComponentSpec{
    std::string package_name;
    std::string plugin_name;
    std::string node_name;
    std::string node_namespace;

    std::vector<std::string> remap_rules;
    std::vector<rcl_interfaces::msg::Parameter> parameters;
    std::vector<rcl_interfaces::msg::Parameter> extra_arguments;

    [[nodiscard]]
    std::string full_node_name() const 
    {
        if (node_namespace == "/"){
            return "/" + node_name;
        }

        return node_namespace + "/" + node_name;
    }
};

} // namespace container_manager