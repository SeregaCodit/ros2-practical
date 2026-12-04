#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <vision_msgs/msg/detection2_d_array.hpp>
#include <cv_bridge/cv_bridge.hpp>

#include <net.h>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

int main(int argc, char ** argv)
{
    rclcpp::init(argc, argv);

    auto node =
        std::make_shared<rclcpp::Node>("object_detector");

    ncnn::Net net;
    cv::Mat image;

    RCLCPP_INFO(
        node->get_logger(),
        "NCNN and OpenCV initialized successfully");

    rclcpp::shutdown();

    return 0;
}