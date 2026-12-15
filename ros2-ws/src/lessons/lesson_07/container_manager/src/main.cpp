#include <cstdlib>
#include <memory>
#include <exception>

#include <rclcpp/rclcpp.hpp>

#include "container_manager/container_manager.hpp"



int main(int argc, char ** argv)
{
    int result = EXIT_SUCCESS;
    rclcpp::init(argc, argv);

    try{
        auto node =
            std::make_shared<container_manager::ContainerManager>();

        rclcpp::spin(node);

        // destroing of ProcessManager runs RAII cleanup of controlled process

    } catch (const std::exception & ex){
        RCLCPP_FATAL(
            rclcpp::get_logger("container_manager"),
            "Fatal error: %s",
            ex.what());
        
        result = EXIT_FAILURE;
    }

    rclcpp::shutdown();

    return result;
}