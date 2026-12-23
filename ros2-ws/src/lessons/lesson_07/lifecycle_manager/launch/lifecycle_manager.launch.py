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

    trigger_topic = LaunchConfiguration(
        "trigger_topic"
    )

    state_topic = LaunchConfiguration(
        "state_topic"
    )

    default_config = PathJoinSubstitution([
        FindPackageShare("lifecycle_manager"),
        "config",
        "lifecycle_manager_test.yaml",
    ])

    manager = Node(
        package="lifecycle_manager",
        executable="lifecycle_manager",
        name=node_name,
        namespace=namespace,
        parameters=[params_file],
        remappings=[
            ("~/trigger", trigger_topic),
            ("~/state", state_topic),
        ],
        output="screen",
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value="/test",
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="lifecycle_manager",
        ),

        DeclareLaunchArgument(
            "params_file",
            default_value=default_config,
        ),

        DeclareLaunchArgument(
            "trigger_topic",
            default_value="~/trigger",
        ),

        DeclareLaunchArgument(
            "state_topic",
            default_value="~/state",
        ),

        manager,
    ])