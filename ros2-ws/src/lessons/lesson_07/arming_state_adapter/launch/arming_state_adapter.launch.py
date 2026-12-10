from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution

from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare

def generate_launch_description():

    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("params_file")
    trigger_topic = LaunchConfiguration("trigger_topic")
    arming_state_topic = LaunchConfiguration("arming_state_topic")


    default_params_file = PathJoinSubstitution([
        FindPackageShare("arming_state_adapter"),
        "config",
        "arming_state_adapter.yaml"
    ])

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value=""
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="arming_state_adapter"
        ),

        DeclareLaunchArgument(
            "params_file",
            default_value=default_params_file,
            description="Absolute path to config file"
        ),

        DeclareLaunchArgument(
            "trigger_topic",
            default_value="trigger"
        ),

        DeclareLaunchArgument(
            "arming_state_topic",
            default_value="arming_state"
        ),

        Node(
            package="arming_state_adapter",
            executable="arming_state_adapter",
            namespace=namespace,
            name=node_name,
            parameters=[params_file],
            remappings=[
                ("trigger", trigger_topic),
                ("arming_state", arming_state_topic)
            ],
            output="screen"
        )
    ])