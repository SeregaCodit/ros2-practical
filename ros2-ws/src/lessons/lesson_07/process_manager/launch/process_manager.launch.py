from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration

from launch_ros.actions import Node


def generate_launch_description():

    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("params_file")
    trigger_topic = LaunchConfiguration("trigger_topic")


    # external graceful shutdown
    sutdown_grace_sec = LaunchConfiguration(
        "sutdown_grace_sec"
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value=""
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="cv_system_manager",
            description="must be the same as in config file"
        ),

        DeclareLaunchArgument(
            "params_file",
            description="Absolute path to PM config file"
        ),

        DeclareLaunchArgument(
            "sutdown_grace_sec",
            default_value="25",
            description="Must be greater than child process sigterm_timeout_ms"
        ),

        DeclareLaunchArgument(
            "trigger_topic",
            default_value ="~/trigger"
        ),

        Node(
            package="process_manager",
            executable="process_manager",
            namespace=namespace,
            name=node_name,
            parameters=[params_file],
            remappings=[
                ("~/trigger", trigger_topic)
            ],

            # kwargs, using in Node parent class ExecuteProcess 
            sigterm_timeout=sutdown_grace_sec,
            sigkill_timeout="6",
            
            output="screen"
        )
    ])