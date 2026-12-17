#include "object_detector/object_detector.hpp"
#include "object_detector/inference_activity.hpp"

#include <functional>
#include <stdexcept>
#include <string>
#include <utility>

#include <cv_bridge/cv_bridge.hpp>

#include <sensor_msgs/image_encodings.hpp>

#include <vision_msgs/msg/detection2_d.hpp>
#include <vision_msgs/msg/object_hypothesis_with_pose.hpp>

#include <course_utils/module_01/robot_qos.hpp>


namespace object_detector{

ObjectDetector::ObjectDetector(
    const rclcpp::NodeOptions & options
) : Node("object_detector", options)
{
    param_listener_ = std::make_shared<object_detector_parameters::ParamListener>(
        get_node_parameters_interface()
    );

    const auto params = param_listener_->get_params();

    DetectorConfig config;
    config.model_param_path = params.model_param_path;
    config.model_bin_path = params.model_bin_path;
    config.input_blob = params.input_blob;
    config.output_blob = params.output_blob;
    config.input_size = static_cast<int>(params.input_size); // int64 by default
    config.num_threads = static_cast<int>(params.num_threads);
    config.num_classes = static_cast<int>(params.num_classes);
    config.max_detections = static_cast<int>(params.max_detections);
    config.enable_fp16_opt = params.enable_fp16_opt;
    config.vulcan_compute = params.vulcan_compute;

    if (
        config.model_bin_path.empty() ||
        config.model_param_path.empty()){
            throw std::runtime_error(
                "NCNN model path must be not empty"
            );
        }

    RCLCPP_INFO(
        get_logger(),
        "Loading NCNN model: %s",
        config.model_param_path.c_str()
    );

    const auto t_start = Clock::now();
    detector_ = std::make_unique<NcnnDetector>(config);
    
    const double loading_ms = std::chrono::duration<double, std::milli>(
        Clock::now() - t_start).count();

    // DETECTION PUBLISHER
    detections_pub_ = create_publisher<DetectionArray>(
        "detection_result",
        robot_qos::detection_result_qos()
    );

    // IMAGE SUBSCRIPTION
    // separate ME groups are executing concurently
    image_group_ = create_callback_group( 
        rclcpp::CallbackGroupType::MutuallyExclusive
    );

    rclcpp::SubscriptionOptions sub_options;

    sub_options.callback_group = image_group_;
    
    image_sub_ = create_subscription<Image>(
        "image_raw",
        robot_qos::image_raw_qos(),
        std::bind(&ObjectDetector::on_image, this, std::placeholders::_1),
        sub_options
    );

    // METRICS TIMER
    metrics_group_ = create_callback_group(
        rclcpp::CallbackGroupType::MutuallyExclusive
    );

    metrics_timer_ = create_wall_timer(
        std::chrono::seconds(
            static_cast<int>(params.metrics_pub_period_sec)
        ),
        std::bind(&ObjectDetector::publish_metrics, this),
        metrics_group_
    );

    // WORKERS
    const auto inference_workers = static_cast<std::size_t>(
        params.inference_workers
    );

    start_workers(inference_workers);

    RCLCPP_INFO(
        get_logger(),
        "ObjectDetector initialized: "
        "model load=%.2f ms, input=%dx%d, "
        "NCNN threads=%d "
        "inference_workers=%zu",
        loading_ms,
        config.input_size,
        config.input_size,
        config.num_threads,
        inference_workers
    );

};


ObjectDetector::~ObjectDetector()
{
    stop_workers();
}


void ObjectDetector::process_frame(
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
        const auto params =
            param_listener_->get_params();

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

        if (stop_token.stop_requested() || !rclcpp::ok(
                get_node_base_interface()->get_context()
            )
        ) {
            return;
        }

        auto output = mk_detection_msg(
            *msg,
            result.detections
        );

        detections_pub_->publish(std::move(output));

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

        metrics_.record_failure();

        RCLCPP_ERROR(
            get_logger(),
            "Frame processing failed: %s",
            ex.what()
        );
    }
}


void ObjectDetector::worker_loop(
    std::stop_token stop_token
){
    while (!stop_token.stop_requested()){
        
        auto frame = frame_queue_.pop(stop_token);

        if (!frame || stop_token.stop_requested()){
            break;
        }

        const double queue_wait_ms =
            std::chrono::duration<double, std::milli>(
                Clock::now() - frame->recived_at
            ).count();

        process_frame(
            std::move(frame->image),
            stop_token,
            queue_wait_ms
        );
    }
}


void ObjectDetector::start_workers(std::size_t count)
{
    if (!workers_.empty()){
        throw std::logic_error(
            "Inference workers are already running"
        );
    }
    
    if (count <= 0){
        throw std::invalid_argument(
            "Inference worker count must be positive"
        );
    }

    workers_.reserve(count);

    for (std::size_t i = 0; i < count; ++i) {
        workers_.emplace_back(
            [this](std::stop_token stop_token){
                worker_loop(stop_token);
            }
        );
    }

    frame_queue_.reopen();
    
    RCLCPP_INFO(
        get_logger(),
        "Started %zu inference workers",
        workers_.size()
    );
}


void ObjectDetector::stop_workers()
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


void ObjectDetector::on_image(Image::ConstSharedPtr msg){
    const auto result = 
        frame_queue_.push(
            PendingFrame{
                std::move(msg),
                Clock::now()
            }
        );

    if (result == FrameQueue::PushResult::REPLACED) {
        metrics_.record_drop();
    }

};


ObjectDetector::DetectionArray::UniquePtr
ObjectDetector::mk_detection_msg(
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


void ObjectDetector::publish_metrics()
{
    const auto params = param_listener_->get_params();

    
    const auto snapshot = metrics_.take_snapshot();
    
    if (!snapshot) {
        return;
    }

    if (!params.verbose){
        return;
    }

    RCLCPP_INFO(
        get_logger(),
        "FPS=%.2f | "
        "preprocess=%.2f ms | "
        "inference=%.2f ms | "
        "postprocess=%.2f ms | "
        "frame_processing=%.2f ms | "
        "queue_wait=%.2f ms | "
        "processed=%llu | "
        "failed=%llu | "
        "dropped=%llu | "
        "active=%u | peak=%u",

        snapshot->fps,
        snapshot->preprocessing_ms,
        snapshot->inference_ms,
        snapshot->postprocessing_ms,
        snapshot->processing_ms,
        snapshot->queue_wait_ms,

        static_cast<unsigned long long>(
            snapshot->processed_frames
        ),

        static_cast<unsigned long long>(
            snapshot->failed_frames
        ),

        static_cast<unsigned long long>(
            snapshot->dropped_frames
        ),

        active_inference_.load(
            std::memory_order_relaxed
        ),

        peak_inference_.load(
            std::memory_order_relaxed
        )
    );
}

} // namespace object_detector
