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

        const auto executor_threads =
            static_cast<std::size_t>(
                node->get_parameter("executor_threads").as_int()
            );

        rclcpp::executors::MultiThreadedExecutor executor(
            rclcpp::ExecutorOptions{},
            executor_threads
        );

        RCLCPP_INFO(
            node->get_logger(),
            "Executor initialized with %zu threads",
            executor.get_number_of_threads()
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