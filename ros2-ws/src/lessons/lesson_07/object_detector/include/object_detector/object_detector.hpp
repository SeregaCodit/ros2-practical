#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>
#include <semaphore>
#include <mutex>
#include <atomic>

#include <rclcpp/rclcpp.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include "object_detector/ncnn_detector.hpp"
#include "object_detector/object_detector_params.hpp"
#include "object_detector/detector_metrics.hpp"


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
    using Clock = std::chrono::steady_clock;
    using InferenceSemaphore = std::counting_semaphore<4>;

    void on_image(Image::ConstSharedPtr msg);
    void publish_metrics();

    DetectionArray mk_detection_msg(
        const Image & image,
        const std::vector<Detection> & detections
    ) const;
    
    
    std::shared_ptr<object_detector_parameters::ParamListener> param_listener_;

    std::unique_ptr<NcnnDetector> detector_;

    std::unique_ptr<InferenceSemaphore> inference_slots_;
    rclcpp::CallbackGroup::SharedPtr inference_group_;
    rclcpp::CallbackGroup::SharedPtr metrics_group_;

    rclcpp::Subscription<Image>::SharedPtr image_sub_;
    rclcpp::Publisher<DetectionArray>::SharedPtr detections_pub_;

    rclcpp::TimerBase::SharedPtr metrics_timer_;


    std::atomic<std::uint32_t> active_inference_{0};
    std::atomic<std::uint32_t> peak_inference_{0};

    DetectorMetrics metrics_;

};

} // namespace object_detector