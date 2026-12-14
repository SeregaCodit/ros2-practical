#include "container_manager/container_manager.hpp"

#include <exception>
#include <memory>

#include <rclcpp/rclcpp.hpp>



int main(int argc, char ** argv)
{
    int result = 0;
    rclcpp::init(argc, argv);

    try{
        auto node =
            std::make_shared<rclcpp::Node>("container_manager");

        rclcpp::spin(node);

        // destroing of ProcessManager runs RAII cleanup of controlled process

    } catch (const std::exception & ex){
        RCLCPP_FATAL(
            rclcpp::get_logger("container_manager"),
            "Fatal error: %s",
            ex.what());
        
        result = 1;
    }

    rclcpp::shutdown();

    return result;
}