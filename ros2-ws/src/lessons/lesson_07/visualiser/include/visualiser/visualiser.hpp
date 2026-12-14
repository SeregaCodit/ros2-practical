#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <optional>

#include <rclcpp/rclcpp.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include <message_filters/subscriber.hpp>
#include <message_filters/synchronizer.hpp>
#include <message_filters/sync_policies/exact_time.hpp>

#include <opencv2/core.hpp>

#include "visualiser/visualiser_params.hpp"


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

    using SyncPolicy = message_filters::sync_policies::ExactTime<
        Image,
        DetectionArray>;
    using Synchronizer = message_filters::Synchronizer<SyncPolicy>;

    using Clock = std::chrono::steady_clock;
    using Params = visualiser_parameters::Params;

    void on_sync(
        const Image::ConstSharedPtr & image,
        const DetectionArray::ConstSharedPtr & detections
    );


    void load_classnames(
        const std::string & metadata_path
    );

    std::string get_classname(const std::string & class_id);

    void draw_detections(
        cv::Mat & image,
        const DetectionArray & detections,
        const Params & params
    );

    void update_metrics(
        double drawing_ms,
        double encoding_ms,
        double callback_ms

    );

    std::shared_ptr<visualiser_parameters::ParamListener> param_listener_;

    std::unordered_map<std::string, std::string> class_names_;

    rclcpp::Publisher<CompressedImage>::SharedPtr processed_image_pub_;

    std::uint64_t processed_frames_{0};
    std::uint64_t failed_frames_{0};
    std::uint64_t window_frames_{0};

    double drawing_sum_ms_{0.0};
    double encoding_sum_ms_{0.0};
    double callback_sum_ms_{0.0};

    std::int64_t recived_frames_{0};
    std::int64_t dropped_frames_{0};

    Clock::time_point window_started_{Clock::now()};

    message_filters::Subscriber<Image> image_sub_;
    message_filters::Subscriber<DetectionArray> detection_sub_;

    std::unique_ptr<Synchronizer> synchronizer_;

    std::optional<rclcpp::Time> last_published_stamp_;


};

} // namespace visualiser