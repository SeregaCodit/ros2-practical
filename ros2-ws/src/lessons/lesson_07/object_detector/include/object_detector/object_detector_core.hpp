#pragma once

#include <chrono>
#include <cstdint>
#include <cstddef>
#include <functional>
#include <atomic>
#include <memory>
#include <stop_token>
#include <thread>
#include <vector>
#include <optional>

#include <sensor_msgs/msg/image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include "object_detector/ncnn_detector.hpp"
#include "object_detector/detector_metrics.hpp"
#include "object_detector/latest_frame_queue.hpp"


namespace object_detector {

struct InferenceParams{
    float confidence_threshold;
    float nms_threshold;
};

class ObjectDetectorCore final
{
public:
    using Image = sensor_msgs::msg::Image;
    using DetectionArray = vision_msgs::msg::Detection2DArray;

    using OutputCallback = std::function<void(DetectionArray::UniquePtr)>;
    using ParamsProvider = std::function<InferenceParams()>;
    using ErrorCallback = std::function<void(const char *)>;

    ObjectDetectorCore(
        const DetectorConfig & config,
        OutputCallback output_callback,
        ParamsProvider params_provider,
        ErrorCallback error_callback = {}
    );

    ObjectDetectorCore(const ObjectDetectorCore &) = delete;

    ObjectDetectorCore & operator=(
            const ObjectDetectorCore &
        ) = delete;

    ObjectDetectorCore(ObjectDetectorCore &&) = delete;

    ObjectDetectorCore & operator=(
            ObjectDetectorCore &&
        ) = delete;

    ~ObjectDetectorCore();

    // Control operations must be externally serialized.
    void start(std::size_t worker_count);

    // Stops and joins all workers.
    // Must not be called from an inference worker.
    void stop();

    // Thread-safe frame submission.
    // Frames submitted to a closed queue are rejected.
    void submit(Image::ConstSharedPtr image);
    
    // Thread-safe metrics snapshot.
    // Resets the current measurement window.
    std::optional<MetricsSnapshot> take_metrics_snapshot();

private:
    using Clock = std::chrono::steady_clock;
    
    struct PendingFrame
    {
        Image::ConstSharedPtr image;
        Clock::time_point received_at;
    };
    
    using FrameQueue = LatestFrameQueue<PendingFrame>;

    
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

    void report_failure(const char * message);
    
    OutputCallback output_callback_;
    ParamsProvider params_provider_;
    ErrorCallback error_callback_;

    std::unique_ptr<NcnnDetector> detector_;
    DetectorMetrics metrics_;

    std::atomic<std::uint32_t> active_inference_{0};
    std::atomic<std::uint32_t> peak_inference_{0};

    FrameQueue frame_queue_;

    // declare workers last!
    std::vector<std::jthread> workers_;


};

} // namespace object_detector