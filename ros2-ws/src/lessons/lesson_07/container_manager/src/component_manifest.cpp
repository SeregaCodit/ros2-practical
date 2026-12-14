#include "container_manager/component_manifest.hpp"

#include <filesystem>
#include <stdexcept>
#include <unordered_set>

#include <ament_index_cpp/get_package_share_directory.hpp>
#include <rclcpp/parameter.hpp>
#include <rclcpp/parameter_map.hpp>
#include <yaml-cpp/yaml.h>


namespace container_manager {

std::vector<ComponentSpec> ComponentManifest::from_yaml(
    const std::string & path
){
    const auto root = YAML::LoadFile(path);
    const auto entries = root["components"];

    if (
        !entries ||
        !entries.IsSequence() ||
        entries.size() == 0
    ){
        throw std::invalid_argument(
            "Manifest must contain components"
        );
    }

    std::vector<ComponentSpec> result;
    std::unordered_set<std::string> names;

    for (const auto & entry : entries){
        ComponentSpec spec;

        spec.package_name = entry["package_name"].as<std::string>();
        spec.plugin_name = entry["plugin_name"].as<std::string>();
        spec.node_name = entry["node_name"].as<std::string>();
        spec.node_namespace = entry["namespace"].as<std::string>();

        if (
            spec.package_name.empty() ||
            spec.plugin_name.empty() ||
            spec.node_name.empty() ||
            spec.node_name.find('/') != std::string::npos ||
            spec.node_namespace.empty() ||
            spec.node_namespace.front() != '/'
        ){
            throw std::invalid_argument(
                "Invalid component descriptor"
            );
        }

        // remove last '/' from namespace if exist
        while (
            spec.node_namespace.size() > 1 &&
            spec.node_namespace.back() == '/'
        ) {
            spec.node_namespace.pop_back();
        }

        // check duplicated names
        const auto fqn = spec.full_node_name();

        if (!names.insert(fqn).second){
            throw std::invalid_argument(
                "Duplicate component name: " + fqn
            );
        }

        if (entry["remap_rules"]){
            spec.remap_rules = entry["remap_rules"].as<std::vector<std::string>>();

        }

        if (entry["params_file"]){
            std::filesystem::path params_path = entry["params_file"].as<std::string>();

            // find packkage share
            if (entry["params_package"]){
                const auto package_share =
                    ament_index_cpp::get_package_share_directory(
                        entry["params_package"].as<std::string>()
                    );
                
                params_path = std::filesystem::path(package_share) / params_path; 
            } else if (params_path.is_relative()){
                params_path =
                    std::filesystem::path(path)
                        .parent_path() / params_path;
            }

            const auto parameter_map =
                rclcpp::parameter_map_from_yaml_file(
                    params_path.string(),
                    fqn.c_str()
                );

            const auto parameters =
                rclcpp::parameters_from_map(
                    parameter_map,
                    fqn.c_str()
                );
            
            if (parameters.empty()){
                throw std::runtime_error(
                    "No matching parameters for " + fqn +
                    " in " + params_path.string()
                );
            }

            for (const auto & parameter : parameters) {
                spec.parameters.push_back(
                    parameter.to_parameter_msg()
                );
            }
        }

        const bool use_ipc =
            entry["use_intra_process_comms"]
                .as<bool>(false);

        spec.extra_arguments.push_back(
            rclcpp::Parameter(
                "use_intra_process_comms",
                use_ipc
            ).to_parameter_msg()
        );

        result.push_back(std::move(spec));
    
    }
    
    return result;

}

} // namespace container_manager