#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include <rclcpp/rclcpp.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include "object_detector/ncnn_detector.hpp"
#include "object_detector/object_detector_params.hpp"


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

    void on_image(Image::ConstSharedPtr msg);

    DetectionArray mk_detection_msg(
        const Image & image,
        const std::vector<Detection> & detections
    ) const;

    void update_metrics(
        const Timings & timings,
        double callback_ms
    );

    
    std::shared_ptr<object_detector_parameters::ParamListener> param_listener_;
    
    std::unique_ptr<NcnnDetector> detector_;

    rclcpp::Subscription<Image>::SharedPtr image_sub_;
    rclcpp::Publisher<DetectionArray>::SharedPtr detections_pub_;

    std::uint64_t processed_frames_{0};
    std::uint64_t failed_frames_{0};
    std::uint64_t window_frames_{0};

    double preprocessing_sum_ms_{0.0};
    double inference_sum_ms_{0.0};
    double postprocessing_sum_ms_{0.0};
    double callback_sum_ms_{0.0};

    Clock::time_point window_started_{Clock::now()};



};

} // namespace object_detector