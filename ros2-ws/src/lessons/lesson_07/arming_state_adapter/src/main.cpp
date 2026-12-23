#include <exception>
#include <memory>

#include <rclcpp/rclcpp.hpp>

#include "arming_state_adapter/arming_state_adapter.hpp"


int main(int argc, char ** argv)
{
    int result = 0;
    rclcpp::init(argc, argv);

    try{
        auto node =
            std::make_shared<arming_state_adapter::ArmingStateAdapter>();

        rclcpp::spin(node);
    } catch (const std::exception & ex){
        RCLCPP_FATAL(
            rclcpp::get_logger("arming_state_adapter"),
            "Fatal error: %s",
            ex.what());
        
        result = 1;
    }

    rclcpp::shutdown();

    return result;
}