#include <exception>
#include <memory>

#include <rclcpp/rclcpp.hpp>

#include "object_detector/object_detector.hpp"

int main(int argc, char ** argv)
{
    int result = 0;
    rclcpp::init(argc, argv);

    try{
        auto node =
            std::make_shared<object_detector::ObjectDetector>();

        rclcpp::executors::MultiThreadedExecutor executor(
            rclcpp::ExecutorOptions{},
            2
        );

        executor.add_node(node);
        executor.spin();
        
    } catch (const std::exception & ex){
        RCLCPP_FATAL(
            rclcpp::get_logger("object_detector"),
            "Fatal error: %s",
            ex.what());
        
        result = 1;
    }

    rclcpp::shutdown();

    return result;
}