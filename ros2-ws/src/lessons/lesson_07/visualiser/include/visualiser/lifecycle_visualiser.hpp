#pragma once

#include <memory>
#include <optional>

#include <rclcpp/rclcpp.hpp>

#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <rclcpp_lifecycle/lifecycle_publisher.hpp>

#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/compressed_image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>

#include <message_filters/subscriber.hpp>
#include <message_filters/synchronizer.hpp>
#include <message_filters/sync_policies/exact_time.hpp>

#include "visualiser/visualiser_core.hpp"
#include "visualiser/visualiser_params.hpp"


namespace visualiser {

class LifecycleDetectionVisualiser final : public rclcpp_lifecycle::LifecycleNode
{
public:
    explicit LifecycleDetectionVisualiser(
        const rclcpp::NodeOptions & options =
            rclcpp::NodeOptions()
    );

    ~LifecycleDetectionVisualiser() override;

private:
    using CallbackReturn = rclcpp_lifecycle::node_interfaces::
        LifecycleNodeInterface::CallbackReturn;

    using State = rclcpp_lifecycle::State;

    using Image = sensor_msgs::msg::Image;
    using CompressedImage = sensor_msgs::msg::CompressedImage;
    using DetectionArray = vision_msgs::msg::Detection2DArray;

    // load metedata, load params,
    // create core, create lifecycle publishers
    CallbackReturn on_configure(const State & state) override;
    // reset metrics
    // activate lifecycle publishers, create synchronizers
    // create regular subscriptions, start render
    CallbackReturn on_activate(const State & state) override;
    // deactivate publisers, destroy synchronizers
    // unsubscribe stop rendering
    CallbackReturn on_deactivate(const State & state) override;
    // free resources
    CallbackReturn on_cleanup(const State & state) override;
    CallbackReturn on_shutdown(const State & state) override;
    CallbackReturn on_error(const State & state) override;

    void release_resources();
    void stop_processing();

    void on_sync(
        const Image::ConstSharedPtr & image,
        const DetectionArray::ConstSharedPtr & detections
    );

    std::shared_ptr<visualiser_parameters::ParamListener> param_listener_;
    
    rclcpp_lifecycle::LifecyclePublisher<CompressedImage>::SharedPtr processed_image_pub_;
    
    std::unique_ptr<DetectionVisualiserCore> core_;
    
    std::optional<rclcpp::Time> last_published_stamp_;
    
    message_filters::Subscriber<Image> image_sub_;
    
    message_filters::Subscriber<DetectionArray> detection_sub_;
    
    using SyncPolicy = message_filters::sync_policies::ExactTime<
    Image,
    DetectionArray>;
    
    using Synchronizer = message_filters::Synchronizer<SyncPolicy>;
    
    std::unique_ptr<Synchronizer> synchronizer_;

    bool accepting_frames_{false};

};

} // namespace visualiser