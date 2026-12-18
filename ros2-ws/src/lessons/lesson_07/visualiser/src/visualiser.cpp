#include "visualiser/visualiser.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include <cv_bridge/cv_bridge.hpp>
#include <sensor_msgs/image_encodings.hpp>



// #include <yaml-cpp/yaml.h>

#include <course_utils/module_01/robot_qos.hpp>


namespace visualiser{

DetectionVisualiser::DetectionVisualiser(
    const rclcpp::NodeOptions & options
) : Node("detection_visualiser", options)
{
    param_listener_ = std::make_shared<visualiser_parameters::ParamListener>(
        get_node_parameters_interface()
    );

    const auto params = param_listener_->get_params();

    core_ = std::make_unique<DetectionVisualiserCore>(
        params.model_metadata_path,

        // METRICS LOGGING
        [this](const std::string & message){
    
            if (!param_listener_->get_params().verbose) {
                return;
            }

            RCLCPP_INFO(
                get_logger(),
                "%s",
                message.c_str()
            );
        }
    );


    processed_image_pub_ = create_publisher<CompressedImage>(
        "processed_image",
        robot_qos::image_processed_qos()
    );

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

    synchronizer_ = std::make_unique<Synchronizer>(
        SyncPolicy(
            static_cast<std::uint32_t>(
                params.sync_queue_size
            )
        ),
        image_sub_,
        detection_sub_
    );

    synchronizer_->registerCallback(
        &DetectionVisualiser::on_sync,
        this
    );
    
    core_->window_started_ = Clock::now();

    RCLCPP_INFO(
        get_logger(),
        "DetectionVisualiser initialized: "
        "ExactTime queue=%u, classes=%zu, JPEG quality=%d",
        static_cast<unsigned>(params.sync_queue_size),
        core_->class_count(),
        static_cast<int>(params.jpeg_quality)
    );
};


void DetectionVisualiser::on_sync(
    const Image::ConstSharedPtr & image,
    const DetectionArray::ConstSharedPtr & detections
){
    // drop frame if newest aready published
    const rclcpp::Time stamp(image->header.stamp);

    if (last_published_stamp_ &&
        stamp <= *last_published_stamp_
    ){
        core_->record_drop();
        return;
    }

    const auto params = param_listener_->get_params();
    
    try{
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





} // namespace visualiser