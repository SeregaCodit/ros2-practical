#include "visualiser/lifecycle_visualiser.hpp"

#include <chrono>
#include <functional>
#include <stdexcept>

#include <course_utils/module_01/robot_qos.hpp>


namespace visualiser {

LifecycleDetectionVisualiser::LifecycleDetectionVisualiser(
    const rclcpp::NodeOptions & options
)   :   LifecycleNode("detection_visualiser", options)
{
    param_listener_ = std::make_shared<visualiser_parameters::ParamListener>(
        get_node_parameters_interface()
    );

    const auto params = param_listener_->get_params();

    RCLCPP_INFO(get_logger(), "INITIALIZED");

}


LifecycleDetectionVisualiser::~LifecycleDetectionVisualiser()
{
    release_resources();
}


void LifecycleDetectionVisualiser::stop_processing()
{
    accepting_frames_ = false;

    image_sub_.unsubscribe();
    detection_sub_.unsubscribe();

    synchronizer_.reset();

    last_published_stamp_.reset();

    if (
        processed_image_pub_ &&
        processed_image_pub_->is_activated()
    ){

        processed_image_pub_->on_deactivate();
    }
}


void LifecycleDetectionVisualiser::release_resources()
{
    stop_processing();

    core_.reset();
    processed_image_pub_.reset();
}


auto LifecycleDetectionVisualiser::on_configure(
    const State &
) -> CallbackReturn
{
    if (!param_listener_) {
        RCLCPP_ERROR(
            get_logger(),
            "param_listener was not created"
        );

        return CallbackReturn::FAILURE;
    }

    try{
        const auto params = param_listener_->get_params();

        core_ = std::make_unique<DetectionVisualiserCore>(
            params.model_metadata_path,

            // METRICS LOGGING
            [this](const std::string & message){
        
                if (!param_listener_->get_params().verbose) {
                    return;
                }

                RCLCPP_INFO(get_logger(), "%s", message.c_str());
            }
        );

        processed_image_pub_ = create_publisher<CompressedImage>(
            "processed_image",
            robot_qos::image_processed_qos()
        );

        
        RCLCPP_INFO(
            get_logger(),
            "LifecycleDetectionVisualiser configured: "
            "ExactTime queue=%u, classes=%zu, JPEG quality=%d",
            static_cast<unsigned>(params.sync_queue_size),
            core_->class_count(),
            static_cast<int>(params.jpeg_quality)
        );
        
        return CallbackReturn::SUCCESS;
    
    } catch (std::exception & ex) {
        release_resources();

        RCLCPP_ERROR(
            get_logger(),
            "Configuration failed: %s",
            ex.what()
        );

        return CallbackReturn::FAILURE;
    }
}


auto LifecycleDetectionVisualiser::on_activate(
    const State &
) -> CallbackReturn 
{
    if (!core_ || !processed_image_pub_){
        RCLCPP_ERROR(
            get_logger(),
            "LifecycleDetectionVisualiser not configured"
        );

        return CallbackReturn::FAILURE;
    }

    try{
        synchronizer_ = std::make_unique<Synchronizer>(
            SyncPolicy(
                static_cast<std::uint32_t>(
                    param_listener_->get_params().sync_queue_size
                )
            ),
            image_sub_,
            detection_sub_
        );

        synchronizer_->registerCallback(
            &LifecycleDetectionVisualiser::on_sync,
            this
        );

        processed_image_pub_->on_activate();
        
        image_sub_.subscribe(
            this,
            "image_raw",
            robot_qos::image_raw_qos()
        );

        detection_sub_.subscribe(
            this,
            "detection_result",
            robot_qos::detection_result_qos()
        );

        core_->reset_metrics();
        last_published_stamp_.reset();
        
        accepting_frames_ = true;
        
        RCLCPP_INFO(
                get_logger(),
                "ACTIVE"
            );

        return CallbackReturn::SUCCESS;
    
    } catch (std::exception & ex) {
        stop_processing();

        RCLCPP_ERROR(
            get_logger(),
            "Activation failed: %s",
            ex.what()
        );

        return CallbackReturn::FAILURE;
    }
}


void LifecycleDetectionVisualiser::on_sync(
    const Image::ConstSharedPtr & image,
    const DetectionArray::ConstSharedPtr & detections
){
    if (!accepting_frames_) {
        return;
    }

    try{
        // drop frame if newest aready published
        const rclcpp::Time stamp(image->header.stamp);

        if (last_published_stamp_ &&
            stamp <= *last_published_stamp_
        ){
            core_->record_drop();
            return;
        }

        const auto params = param_listener_->get_params();
    
        auto output = core_->render(
            image,
            detections,
            params
        );

        processed_image_pub_->publish(std::move(output));

        last_published_stamp_ = stamp;

    }  catch (const std::exception & ex) {

        core_->record_failure();

        RCLCPP_ERROR_THROTTLE(
            get_logger(),
            *get_clock(),
            2000,
            "Visualisation failed: %s",
            ex.what()
        );
    }
}


auto LifecycleDetectionVisualiser::on_deactivate(
    const State &
) -> CallbackReturn 
{
    stop_processing();
    return CallbackReturn::SUCCESS;
}


auto LifecycleDetectionVisualiser::on_cleanup(
    const State &
) -> CallbackReturn 
{
    release_resources();
    return CallbackReturn::SUCCESS;
}


auto LifecycleDetectionVisualiser::on_shutdown(
    const State &
) -> CallbackReturn 
{
    release_resources();
    return CallbackReturn::SUCCESS;
}


auto LifecycleDetectionVisualiser::on_error(
    const State &
) -> CallbackReturn 
{
    release_resources();
    return CallbackReturn::SUCCESS;
}

} // namespace visualiser