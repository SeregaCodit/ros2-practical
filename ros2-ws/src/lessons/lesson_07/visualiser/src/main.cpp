#include <exception>
#include <memory>

#include <rclcpp/rclcpp.hpp>

#include "visualiser/visualiser.hpp"


int main(int argc, char ** argv)
{
    int result = 0;
    rclcpp::init(argc, argv);

    try{
        auto node =
            std::make_shared<visualiser::DetectionVisualiser>();

        rclcpp::spin(node);
    } catch (const std::exception & ex){
        RCLCPP_FATAL(
            rclcpp::get_logger("visualizer"),
            "Fatal error: %s",
            ex.what());
        
        result = 1;
    }

    rclcpp::shutdown();

    return result;
}