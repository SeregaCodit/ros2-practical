from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import PathJoinSubstitution, LaunchConfiguration

from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("params_file")
    image_topic = LaunchConfiguration("image_topic")
    detection_results_topic = LaunchConfiguration("detection_results_topic")

    default_config = PathJoinSubstitution([
        FindPackageShare("visualiser"),
        "config",
        "visualiser.yaml"
    ])

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value=""
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="visualiser"
        ),

        DeclareLaunchArgument(
            "params_file",
            default_value=default_config,
            description="absolute path to parameters file"
        ),

        DeclareLaunchArgument(
            "image_topic",
            default_value="camera_01/image_raw"
        ),

        DeclareLaunchArgument(
            "detection_results_topic",
            default_value="object_detector/result"
        ),

        Node(
            package="visualiser",
            executable="visualiser",
            namespace=namespace,
            name=node_name,
            parameters=[params_file],
            remappings=[
                ("image_raw", image_topic),
                ("detection_result", detection_results_topic),
                ("processed_image", "~/processed_image")
            ],
            output="screen"
        )
    ])