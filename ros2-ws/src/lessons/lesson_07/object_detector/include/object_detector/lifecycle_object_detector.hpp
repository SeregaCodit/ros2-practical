#pragma once

#include <memory>

#include <rclcpp/rclcpp.hpp>

#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <rclcpp_lifecycle/lifecycle_publisher.hpp>

#include "object_detector/object_detector_core.hpp"
#include "object_detector/object_detector_params.hpp"


namespace object_detector {

class LifecycleObjectDetector final : public rclcpp_lifecycle::LifecycleNode
{
public:
    explicit LifecycleObjectDetector(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

private:
    using CallbackReturn = rclcpp_lifecycle::node_interfaces::
        LifecycleNodeInterface::CallbackReturn;

    using State = rclcpp_lifecycle::State;
    using Image = sensor_msgs::msg::Image;
    using DetectionArray = vision_msgs::msg::Detection2DArray;

    CallbackReturn on_configure(const State & state);
    CallbackReturn on_activate(const State & state);    
    CallbackReturn on_deactivate(const State & state);    
    CallbackReturn on_cleanup(const State & state);    
    CallbackReturn on_shutdown(const State & state);
    CallbackReturn on_error(const State & state);

    void on_image(Image::ConstSharedPtr msg);
    void publish_metrics();

    std::shared_ptr<object_detector_parameters::ParamListener> param_listener_;
    
    rclcpp_lifecycle::LifecyclePublisher<DetectionArray>::SharedPtr detections_pub_;
    rclcpp::Subscription<Image>::SharedPtr image_sub_;
    
    // leave only the metrics group to ensure parallel publishing
    // keep the image callback group as default to simplify
    // resource managment between lifecycle callbacks and inference
    rclcpp::CallbackGroup::SharedPtr metrics_group_;
    rclcpp::TimerBase::SharedPtr metrics_timer_;
    std::mutex metrics_lifecycle_mutex_;
    bool metrics_enabled_{false};
    std::uint64_t metrics_session_id_{0};

    bool accepting_frames_{false};

    std::unique_ptr<ObjectDetectorCore> core_;
};

} // namespace object_detector