from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution

from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare

def generate_launch_description():
    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("config_file")

    default_config = PathJoinSubstitution([
        FindPackageShare("camera_driver"),
        "config",
        "camera.yaml"
    ])

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value="cv",
            description="camera namespace"
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="camera_01",
            description="camera node name",
        ),

        DeclareLaunchArgument(
            "config_file",
            default_value=default_config,
            description="absolute path to camera configuration file"
        ),

        Node(
            package="camera_ros",
            executable="camera_node",
            namespace=namespace,
            name=node_name,
            parameters=[params_file],
            output="screen"
        )
    ])