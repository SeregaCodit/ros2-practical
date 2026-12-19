#include <rclcpp_components/register_node_macro.hpp>
#include "visualiser/visualiser.hpp"
#include "visualiser/lifecycle_visualiser.hpp"

RCLCPP_COMPONENTS_REGISTER_NODE(
    visualiser::DetectionVisualiser
)

RCLCPP_COMPONENTS_REGISTER_NODE(
    visualiser::LifecycleDetectionVisualiser
)