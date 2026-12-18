#pragma once

#include <memory>

#include <rclcpp/rclcpp.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include "object_detector/object_detector_params.hpp"
#include "object_detector/object_detector_core.hpp"



namespace object_detector{

class ObjectDetector final : public rclcpp::Node
{
public:
    explicit ObjectDetector(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );


private:    
    using Image = sensor_msgs::msg::Image;
    using DetectionArray = vision_msgs::msg::Detection2DArray;

    void on_image(Image::ConstSharedPtr msg);
    void publish_metrics();
    
    std::shared_ptr<object_detector_parameters::ParamListener> param_listener_;
    
    rclcpp::CallbackGroup::SharedPtr image_group_;
    rclcpp::CallbackGroup::SharedPtr metrics_group_;
    
    rclcpp::Publisher<DetectionArray>::SharedPtr detections_pub_;
    rclcpp::Subscription<Image>::SharedPtr image_sub_;
    
    rclcpp::TimerBase::SharedPtr metrics_timer_;
    
    std::unique_ptr<ObjectDetectorCore> core_;
};

} // namespace object_detector