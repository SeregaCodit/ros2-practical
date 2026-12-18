#include "object_detector/object_detector_core.hpp"

#include "object_detector/inference_activity.hpp"

#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <cstdio>

#include <cv_bridge/cv_bridge.hpp>

#include <sensor_msgs/image_encodings.hpp>

namespace object_detector {

ObjectDetectorCore::ObjectDetectorCore(
    const DetectorConfig & config,
    OutputCallback output_callback,
    ParamsProvider params_provider,
    ErrorCallback error_callback
) 
    :   output_callback_(std::move(output_callback)), 
        params_provider_(std::move(params_provider)), 
        error_callback_(std::move(error_callback))
{
    if (!output_callback_) {
        throw std::invalid_argument(
            "Output callback must not be emty"
        );
    }

    if (!params_provider_) {
        throw std::invalid_argument(
            "Params provider must be not empty"
        );
    }

    if (
        config.model_param_path.empty() ||
        config.model_bin_path.empty()
    ) {
        throw std::invalid_argument(
            "NCNN model paths must not be empty"
        );
    }

    detector_ = std::make_unique<NcnnDetector>(config);
}


ObjectDetectorCore::~ObjectDetectorCore()
{
    stop();
}


void ObjectDetectorCore::start(std::size_t worker_count){
    if (!workers_.empty()){
        throw std::logic_error(
            "Inference workers are already running"
        );
    }
    
    if (worker_count <= 0){
        throw std::invalid_argument(
            "Inference worker count must be positive"
        );
    }

    metrics_.reset_window();
    workers_.reserve(worker_count);

    active_inference_.store(
        0,
        std::memory_order_relaxed
    );
    
    peak_inference_.store(
        0,
        std::memory_order_relaxed
    );
    
    (void)metrics_.take_snapshot();
    frame_queue_.reopen();

    try{
        for (std::size_t i = 0; i < worker_count; ++i) {
            workers_.emplace_back(
                [this](std::stop_token stop_token){
                    worker_loop(stop_token);
                }
            );
        }

    } catch (...) {
        stop();
        throw;
    }
}

void ObjectDetectorCore::stop()
{
    for (auto & worker : workers_){
        worker.request_stop();
    }

    frame_queue_.close();

    for (auto & worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }

    workers_.clear();
}


void ObjectDetectorCore::submit(Image::ConstSharedPtr image)
{
    if (!image){
        return;
    }

    const auto result = frame_queue_.push(
            PendingFrame{std::move(image), Clock::now()}
        );

    if (result == FrameQueue::PushResult::REPLACED) {
        metrics_.record_drop();
    }
}


void ObjectDetectorCore::worker_loop(
    std::stop_token stop_token
){
    while (!stop_token.stop_requested()){
        
        auto frame = frame_queue_.pop(stop_token);

        if (!frame || stop_token.stop_requested()){
            break;
        }

        const double queue_wait_ms =
            std::chrono::duration<double, std::milli>(
                Clock::now() - frame->received_at
            ).count();

        process_frame(
            std::move(frame->image),
            stop_token,
            queue_wait_ms
        );
    }
}


void ObjectDetectorCore::process_frame(
    Image::ConstSharedPtr msg,
    std::stop_token stop_token,
    double queue_wait_ms
)
{
    const auto started = Clock::now();

    InferenceActivity activity(
        active_inference_,
        peak_inference_
    );

    try {
        const auto params = params_provider_();

        const auto cv_image = cv_bridge::toCvShare(
            msg,
            sensor_msgs::image_encodings::BGR8
        );

        const auto result = detector_->infer(
            cv_image->image,
            static_cast<float>(
                params.confidence_threshold
            ),
            static_cast<float>(
                params.nms_threshold
            )
        );

        if (stop_token.stop_requested()) {
            return;
        }

        auto output = mk_detection_msg(
            *msg,
            result.detections
        );

        output_callback_(std::move(output));

        const double processing_ms =
            std::chrono::duration<double, std::milli>(
                Clock::now() - started
            ).count();

        metrics_.record_success(
            result.timings,
            processing_ms,
            queue_wait_ms
        );

    } catch (const std::exception & ex) {
        report_failure(ex.what());
    } catch (...) {
        report_failure("Unknown frame processing error");
    }
}



ObjectDetectorCore::DetectionArray::UniquePtr
ObjectDetectorCore::mk_detection_msg(
    const Image & image,
    const std::vector<Detection> & detections) const
{
    auto output = std::make_unique<DetectionArray>();

    output->header = image.header;
    output->detections.reserve(
        detections.size()
    );

    for (const auto & detection : detections){
        vision_msgs::msg::Detection2D msg;

        msg.header = image.header;

        msg.bbox.center.position.x = 
            detection.bbox.x + detection.bbox.width / 2.0;
        msg.bbox.center.position.y = 
            detection.bbox.y + detection.bbox.height / 2.0;
        msg.bbox.center.theta = 0.0;
        msg.bbox.size_x = detection.bbox.width;
        msg.bbox.size_y = detection.bbox.height;

        vision_msgs::msg::ObjectHypothesisWithPose hypothesis;

        hypothesis.hypothesis.class_id = std::to_string(detection.class_id);
        hypothesis.hypothesis.score = detection.confidence;

        msg.results.push_back(
            std::move(hypothesis)
        );

        output->detections.push_back(
            std::move(msg)
        );
    }

    return output;
}


std::optional<MetricsSnapshot> 
ObjectDetectorCore::take_metrics_snapshot()
{
    auto snapshot = metrics_.take_snapshot();

    if (!snapshot) {
        return std::nullopt;
    }

    snapshot->active_inference =
        active_inference_.load(
            std::memory_order_relaxed
        );

    snapshot->peak_inference =
        peak_inference_.load(
            std::memory_order_relaxed
        );

    return snapshot;
}


void ObjectDetectorCore::report_failure(const char * message)
{
    metrics_.record_failure();

    if (error_callback_) {
        try {
            error_callback_(message);
            return;

        } catch (...) {
            // A logging callback must not terminate
            // the inference worker.
        }
    }

    std::fprintf(
        stderr,
        "ObjectDetectorCore: %s\n",
        message
    );
}

} // namespace object_detector