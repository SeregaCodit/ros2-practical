#pragma once

#include <chrono>
#include <memory>
#include <optional>

#include <rclcpp/rclcpp.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include <message_filters/subscriber.hpp>
#include <message_filters/synchronizer.hpp>
#include <message_filters/sync_policies/exact_time.hpp>

// #include <opencv2/core.hpp>

#include "visualiser/visualiser_params.hpp"
#include "visualiser/visualiser_core.hpp"


namespace visualiser{

class DetectionVisualiser final : public rclcpp::Node
{
public:
    explicit DetectionVisualiser(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

private:
    using Image = sensor_msgs::msg::Image;
    using CompressedImage = sensor_msgs::msg::CompressedImage;
    using DetectionArray = vision_msgs::msg::Detection2DArray;

    using Clock = std::chrono::steady_clock;
    using Params = visualiser_parameters::Params;
    
    void on_sync(
        const Image::ConstSharedPtr & image,
        const DetectionArray::ConstSharedPtr & detections
    );
    
    std::shared_ptr<visualiser_parameters::ParamListener> param_listener_;
    
    rclcpp::Publisher<CompressedImage>::SharedPtr processed_image_pub_;
    
    std::unique_ptr<DetectionVisualiserCore> core_;
    
    std::optional<rclcpp::Time> last_published_stamp_;
    
    message_filters::Subscriber<Image> image_sub_;
    
    message_filters::Subscriber<DetectionArray> detection_sub_;
    
    using SyncPolicy = message_filters::sync_policies::ExactTime<
    Image,
    DetectionArray>;
    
    using Synchronizer = message_filters::Synchronizer<SyncPolicy>;
    
    std::unique_ptr<Synchronizer> synchronizer_;
    
    
};

} // namespace visualiser