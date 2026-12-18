#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <functional>

#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include <opencv2/core.hpp>

#include "visualiser/visualiser_params.hpp"


namespace visualiser {
    class DetectionVisualiserCore final
{
public:
    using MetricsCallback = std::function<void(const std::string &)>;
    using Image = sensor_msgs::msg::Image;
    using CompressedImage = sensor_msgs::msg::CompressedImage;
    using DetectionArray = vision_msgs::msg::Detection2DArray;
    using Clock = std::chrono::steady_clock;
    using Params = visualiser_parameters::Params;

    explicit DetectionVisualiserCore(
        const std::string & metadate_path,
        MetricsCallback = {}
    );

    CompressedImage::UniquePtr render(
        const Image::ConstSharedPtr & image,
        const DetectionArray::ConstSharedPtr & detections,
        const Params & params
    );

    void record_failure();
    void record_drop();
    std::size_t class_count();

    void reset_metrics();
    
    Clock::time_point window_started_{Clock::now()};
    
    private:
    void load_classnames(
        const std::string & metadata_path
    );
    
    void update_metrics(
        double drawing_ms,
        double encoding_ms,
        double callback_ms
        
    );
    
    void reset_metrics_window();

    MetricsCallback metrics_callback_;
    
    std::string get_classname(const std::string & class_id);
    
    void draw_detections(
        cv::Mat & image,
        const DetectionArray & detections,
        const Params & params
    );
    
    std::unordered_map<std::string, std::string> class_names_;

    std::uint64_t processed_frames_{0};
    std::uint64_t failed_frames_{0};
    std::uint64_t window_frames_{0};
    std::uint64_t dropped_frames_{0};

    double drawing_sum_ms_{0.0};
    double encoding_sum_ms_{0.0};
    double callback_sum_ms_{0.0};

    cv::Mat drawing_buffer_;

};

} // namespace visualiser