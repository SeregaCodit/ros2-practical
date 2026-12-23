#pragma once

#include <chrono>
#include <rclcpp/qos.hpp>

namespace robot_qos{

    inline rclcpp::QoS arming_state_qos(){
        return rclcpp::QoS(rclcpp::KeepLast(1))
        .reliable()
        .transient_local()
        .liveliness(
            RMW_QOS_POLICY_LIVELINESS_AUTOMATIC
        )
        .liveliness_lease_duration(
            std::chrono::seconds(2)
        );
    }

    inline rclcpp::QoS button_pressed_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(5) 
        )
        .reliable()
        .durability_volatile()
        .deadline(std::chrono::milliseconds(300));
    }

    inline rclcpp::QoS set_led_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(2)
        )
        .reliable()
        .durability_volatile();
    }

    inline rclcpp::QoS button_adapter_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(5)
        )
        .reliable()
        // if the server or the service is started later,
        // they will ignore previous adapter messages
        .durability_volatile();
    }

    inline rclcpp::QoS image_raw_qos(){
        return rclcpp::SensorDataQoS().keep_last(1);
    }

    inline rclcpp::QoS image_processed_qos(){
        return rclcpp::SensorDataQoS().keep_last(1);
    }

    inline rclcpp::QoS detection_result_qos(){
        return rclcpp::ServicesQoS().keep_last(1);
    }

    inline rclcpp::QoS state_adapter_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(1)
        )
        .reliable()
        .durability_volatile();
    }

    inline rclcpp::QoS process_manager_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(1)
        )
        .reliable()
        .transient_local();
    }
    
    inline rclcpp::QoS container_manager_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(1)
        )
        .reliable()
        .transient_local();
    }

    inline rclcpp::QoS aggregated_lifecycle_qos(){
        return rclcpp::QoS(
            rclcpp::KeepLast(1)
        )
        .reliable()
        .transient_local();
    }
    
} // namespace robot_qos