#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>
#include <mutex>
#include <atomic>
#include <stop_token>
#include <thread>

#include <rclcpp/rclcpp.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include "object_detector/ncnn_detector.hpp"
#include "object_detector/object_detector_params.hpp"
#include "object_detector/detector_metrics.hpp"
#include "object_detector/latest_frame_queue.hpp"


namespace object_detector{

class ObjectDetector final : public rclcpp::Node
{
public:
    explicit ObjectDetector(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

    ~ObjectDetector() override;

private:
    using Image = sensor_msgs::msg::Image;
    using DetectionArray = vision_msgs::msg::Detection2DArray;
    using Clock = std::chrono::steady_clock;
    
    struct PendingFrame
    {
        Image::ConstSharedPtr image;
        Clock::time_point recived_at;
    };
    
    using FrameQueue = LatestFrameQueue<PendingFrame>;

    void on_image(Image::ConstSharedPtr msg);
    void publish_metrics();

    void start_workers(std::size_t count);
    void stop_workers();
    void worker_loop(std::stop_token stop_token);
    void process_frame(
        Image::ConstSharedPtr msg,
        std::stop_token stop_token,
        double queue_wait_ms
    );

    DetectionArray::UniquePtr mk_detection_msg(
        const Image & image,
        const std::vector<Detection> & detections
    ) const;
    
    
    std::shared_ptr<object_detector_parameters::ParamListener> param_listener_;

    std::unique_ptr<NcnnDetector> detector_;
    DetectorMetrics metrics_;

    std::atomic<std::uint32_t> active_inference_{0};
    std::atomic<std::uint32_t> peak_inference_{0};

    rclcpp::CallbackGroup::SharedPtr image_group_;
    rclcpp::CallbackGroup::SharedPtr metrics_group_;

    rclcpp::Publisher<DetectionArray>::SharedPtr detections_pub_;
    rclcpp::Subscription<Image>::SharedPtr image_sub_;

    rclcpp::TimerBase::SharedPtr metrics_timer_;

    FrameQueue frame_queue_;

    // declare workers last!
    std::vector<std::jthread> workers_;



};

} // namespace object_detector