#include <memory>

#include <rclcpp/rclcpp.hpp>

#include "lifecycle_manager/lifecycle_manager.hpp"


int main(int argc, char ** argv)
{
    int result = 0;

    rclcpp::init(argc, argv);

    try {
        auto node =
            std::make_shared<lifecycle_manager::LifecycleManager>();

        rclcpp::spin(node);
    }
    catch (const std::exception & ex) {
        RCLCPP_FATAL(
            rclcpp::get_logger("lifecycle_manager"),
            "Fatal error: %s",
            ex.what()
        );

        result = 1;
    }

    rclcpp::shutdown();

    return result;
}