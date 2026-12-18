#include "object_detector/lifecycle_object_detector.hpp"

#include <functional>
#include <chrono>
#include <utility>

#include <course_utils/module_01/robot_qos.hpp>


namespace object_detector {

LifecycleObjectDetector::LifecycleObjectDetector(
    const rclcpp::NodeOptions & options
) : LifecycleNode("object_detector", options)
{
    param_listener_ = std::make_shared<object_detector_parameters::ParamListener>(
        get_node_parameters_interface()
    );

    metrics_group_ = create_callback_group(
        rclcpp::CallbackGroupType::MutuallyExclusive
    );

    RCLCPP_INFO(
        get_logger(),
        "LifecycleObjectDetector created"
    );
}


LifecycleObjectDetector::~LifecycleObjectDetector()
{
    release_resources();
}


auto LifecycleObjectDetector::on_activate(
    const State &
) -> CallbackReturn
{
    try
    {
        if (!core_ || !detections_pub_){
            RCLCPP_ERROR(
                get_logger(),
                "ObjectDetector is not configured"
            );
            
            return CallbackReturn::FAILURE;
        }
        
        const auto params = param_listener_->get_params();

        // activate detection publisher
        detections_pub_->on_activate(); 

        
        // START INFERENCE
        core_->start(
            static_cast<std::size_t>(
                params.inference_workers
            )
        );
        
        image_sub_ = create_subscription<Image>(
            "image_raw",
            robot_qos::image_raw_qos(),
            std::bind(&LifecycleObjectDetector::on_image, this, std::placeholders::_1)
        );
        
        {
            std::lock_guard lock(metrics_lifecycle_mutex_);
            const auto metrics_id = ++metrics_session_id_;

            metrics_timer_ = create_wall_timer(
                std::chrono::seconds(
                    static_cast<int>(params.metrics_pub_period_sec)
                ),
                [this, metrics_id]() {
                    this->publish_metrics(metrics_id);
                },
                metrics_group_
            );

            metrics_enabled_ = true;
        }

        accepting_frames_ = true;

        RCLCPP_INFO(
            get_logger(),
            "ACTIVE"
        );

        return CallbackReturn::SUCCESS;
    }
    catch(const std::exception& ex)
    {
        stop_processing();

        RCLCPP_ERROR(
            get_logger(),
            "Activation failed: %s",
            ex.what()
        );

        return CallbackReturn::FAILURE;
    }
    
}


auto LifecycleObjectDetector::on_configure(
    const State &
) -> CallbackReturn
{
    try{
        const auto params = param_listener_->get_params();
        const auto config = get_detector_config(params);    
        
        detections_pub_ =
            create_publisher<DetectionArray>(
                "detection_result",
                robot_qos::detection_result_qos()
            );

        RCLCPP_INFO(
            get_logger(),
            "Loading NCNN model: %s",
            config.model_param_path.c_str()
        );

        const auto started = std::chrono::steady_clock::now();
        // CORE
        core_ = std::make_unique<ObjectDetectorCore>(
            config,
            // output callback
            [this](DetectionArray::UniquePtr output){
                if (!rclcpp::ok(
                    get_node_base_interface()->get_context()
                )) {
                    return;
                }

                detections_pub_->publish(std::move(output));
            },
            // params privider
            [this]()->InferenceParams{
                const auto params = param_listener_->get_params();

                return InferenceParams{
                    static_cast<float>(params.confidence_threshold),
                    static_cast<float>(params.nms_threshold),
                };
            },
            //error callback
            [this](const char * message){
                RCLCPP_ERROR(
                    get_logger(),
                    "Frame processing failed: %s",
                    message
                );
            }
        );

        const double loading_ms =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started
            ).count();

        RCLCPP_INFO(
            get_logger(),
            "ObjectDetector initialized: "
            "model loaded in %f ms, input=%dx%d, "
            "NCNN threads=%d "
            "inference_workers=%zu",
            loading_ms,
            config.input_size,
            config.input_size,
            config.num_threads,
            static_cast<std::size_t>(
                params.inference_workers
            )
        );

        return CallbackReturn::SUCCESS;

    } catch (const std::exception & ex) {
        release_resources();

        RCLCPP_ERROR(
            get_logger(),
            "Configuration failed: %s",
            ex.what()
        );

        return CallbackReturn::FAILURE;
    } 
}


auto LifecycleObjectDetector::get_detector_config(
    const object_detector_parameters::Params & params
) -> DetectorConfig
{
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

    return config;
}


auto LifecycleObjectDetector::on_deactivate(
    const State &
) -> CallbackReturn
{
    stop_processing();
    return CallbackReturn::SUCCESS;
}


void LifecycleObjectDetector::stop_processing()
{
    accepting_frames_ = false;
    {
        std::lock_guard lock(metrics_lifecycle_mutex_);
        metrics_enabled_ = false;
    }
    
    image_sub_.reset();

    if (metrics_timer_) {
        metrics_timer_->cancel();
        metrics_timer_.reset();
    }

    if (core_) {
        core_->stop();
    }

    if (
        detections_pub_ &&
        detections_pub_->is_activated()
    ) {
        detections_pub_->on_deactivate();
    }

}


void LifecycleObjectDetector::release_resources(){
    stop_processing();

    core_.reset();
    detections_pub_.reset();
    metrics_group_.reset();
}


auto LifecycleObjectDetector::on_cleanup(
    const State &
) -> CallbackReturn
{
    release_resources();
    return CallbackReturn::SUCCESS;
}


auto LifecycleObjectDetector::on_shutdown(
    const State &
) -> CallbackReturn
{
    release_resources();
    return CallbackReturn::SUCCESS;
}


auto LifecycleObjectDetector::on_error(
    const State &
) -> CallbackReturn
{
    release_resources();
    return CallbackReturn::SUCCESS;
}


void LifecycleObjectDetector::on_image(
    Image::ConstSharedPtr msg
){
    if (!accepting_frames_){
        return;
    }

    core_->submit(std::move(msg));
}


void LifecycleObjectDetector::publish_metrics(
    const std::uint64_t session_id
)
{
    std::lock_guard lock(metrics_lifecycle_mutex_);

    if (
        !metrics_enabled_ ||
        !core_ ||
        session_id != metrics_session_id_
    ){
        return;
    }

    const auto params = param_listener_->get_params();
    
    if (!params.verbose){
        return;
    }

    const auto snapshot = core_->take_metrics_snapshot();
    
    if (!snapshot) {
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

        static_cast<unsigned int>(
            snapshot->active_inference
        ),

        static_cast<unsigned int>(
            snapshot->peak_inference
        )
    );
}

} // namespace object_detector