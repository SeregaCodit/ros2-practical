from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import (
    LaunchConfiguration,
    PathJoinSubstitution,
)

from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("params_file")
    trigger_topic = LaunchConfiguration("trigger_topic")

    return LaunchDescription([
        DeclareLaunchArgument(
            "node_name",
            default_value="container_manager",
        ),
        DeclareLaunchArgument(
            "namespace",
            default_value="",
        ),
        DeclareLaunchArgument(
            "params_file",
            default_value=PathJoinSubstitution([
                FindPackageShare("container_manager"),
                "config",
                "container_manager.yaml",
            ]),
        ),
        DeclareLaunchArgument(
            "trigger_topic",
            default_value="~/trigger"
        ),

        Node(
            package="container_manager",
            executable="container_manager",
            name=node_name,
            namespace=namespace,
            parameters=[params_file],
            remappings=[
                ("~/trigger", trigger_topic)
            ],
            output="screen",
        ),
    ])