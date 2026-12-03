from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch.launch_description_sources import (
    PythonLaunchDescriptionSource,
)

from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    system_ns = LaunchConfiguration("system_ns")
    
    camera_params = LaunchConfiguration("camera_params")
    camera_params_default = PathJoinSubstitution([
        FindPackageShare("camera_driver"),
        "config",
        "camera.yaml"
    ])

    camera_launch_description = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            PathJoinSubstitution([
                FindPackageShare("camera_driver"),
                "launch",
                "camera.launch.py"
            ])
        ),

        launch_arguments={
            "namespace": system_ns,
            "node_name": "camera_01",
            "config_file": camera_params
        }.items()
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "system_ns",
            default_value="cv",
            description="system namespace"
        ),

        DeclareLaunchArgument(
            "camera_params",
            default_value=camera_params_default,
            description="absolute path to camera parameters file"
        ),

        camera_launch_description
    ])


