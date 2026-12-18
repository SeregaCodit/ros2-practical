#include <rclcpp_components/register_node_macro.hpp>
#include "object_detector/object_detector.hpp"
#include "object_detector/lifecycle_object_detector.hpp"

RCLCPP_COMPONENTS_REGISTER_NODE(
    object_detector::ObjectDetector
)

RCLCPP_COMPONENTS_REGISTER_NODE(
    object_detector::LifecycleObjectDetector
)