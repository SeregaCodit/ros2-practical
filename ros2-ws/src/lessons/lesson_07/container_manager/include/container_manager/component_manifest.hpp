#pragma once

#include <string>
#include <vector>

#include "container_manager/component_spec.hpp"


namespace container_manager{

class ComponentManifest final
{
public:
    static std::vector<ComponentSpec> from_yaml(
        const std::string & path
    );
};

} // namespace container_manager