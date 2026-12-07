from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution

from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("params_file")
    image_topic = LaunchConfiguration("image_topic")

    default_config = PathJoinSubstitution([
        FindPackageShare("object_detector"),
        "config",
        "object_detector.yaml"
    ])

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value="cv"
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="object_detector"
        ),

        DeclareLaunchArgument(
            "params_file",
            default_value=default_config
        ),

        DeclareLaunchArgument(
            "image_topic",
            default_value="camera_01/image_raw"
        ),

        Node(
            package="object_detector",
            executable="object_detector",
            namespace=namespace,
            name=node_name,
            parameters=[params_file],
            remappings=[
                ("image_raw", image_topic),
                ("detection_result", "~/result")
            ],
            output="screen"
        )
    ])