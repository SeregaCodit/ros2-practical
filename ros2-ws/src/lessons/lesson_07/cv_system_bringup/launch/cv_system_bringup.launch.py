from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription, GroupAction
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch.launch_description_sources import (
    PythonLaunchDescriptionSource,
)

from launch_ros.actions import PushROSNamespace
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    system_ns = LaunchConfiguration("system_ns")

    # CAMERA
    camera_params = LaunchConfiguration("camera_params")
    camera_node_name = LaunchConfiguration("camera_node_name")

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
            "node_name": camera_node_name,
            "params_file": camera_params
        }.items()
    )
    
    # OBJECT DETECTOR
    object_detector_params = LaunchConfiguration("object_detector_params")
    object_detector_node_name = LaunchConfiguration("object_detector_node_name")

    object_detector_params_default = PathJoinSubstitution([
        FindPackageShare("object_detector"),
        "config",
        "object_detector.yaml"
    ])

    object_detector_launch_description = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            PathJoinSubstitution([
                FindPackageShare("object_detector"),
                "launch",
                "object_detector.launch.py"
            ])
        ),
        launch_arguments={
            "node_name": object_detector_node_name,
            "params_file": object_detector_params,
            "image_topic": [camera_node_name, "/image_raw"]
        }.items()
    )

    # DETECTION VISUALISER
    visualiser_params = LaunchConfiguration("detection_visualiser_params")
    visualiser_node_name = LaunchConfiguration("visualiser_node_name")

    detection_visualiser_params = PathJoinSubstitution([
        FindPackageShare("visualiser"),
        "config",
        "visualiser.yaml"
    ])

    detection_visualiser_launch_description = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            PathJoinSubstitution([
                FindPackageShare("visualiser"),
                "launch",
                "detection_visualiser.launch.py"
            ])
        ),
        launch_arguments={
            "node_name": visualiser_node_name,
            "params_file": visualiser_params,
            "image_topic": [camera_node_name, "/image_raw"],
            "detection_results_topic": [object_detector_node_name, "/result"]
        }.items()
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "system_ns",
            default_value="cv",
            description="system namespace"
        ),
        #CAMERA ARGS
        DeclareLaunchArgument(
            "camera_params",
            default_value=camera_params_default,
            description="absolute path to camera parameters file"
        ),

        DeclareLaunchArgument(
            "camera_node_name",
            default_value="camera_01"
        ),
        # OBJECT DETECTOR ARGS
        DeclareLaunchArgument(
            "object_detector_node_name",
            default_value="object_detector"
        ),

        DeclareLaunchArgument(
            "object_detector_params",
            default_value=object_detector_params_default,
            description="absolute path to object detector parameters file"
        ),
        # DETECTION VISUALISER ARGS
        DeclareLaunchArgument(
            "visualiser_node_name",
            default_value="visualiser"
        ),

        DeclareLaunchArgument(
            "detection_visualiser_params",
            default_value=detection_visualiser_params,
            description="absolute path to detection visualiser parameters file"
        ),
        # LAUNCH DESCRIPTIONS
        GroupAction(
            actions=[
                PushROSNamespace(system_ns),

                GroupAction(
                    scoped=True,
                    actions=[
                        camera_launch_description
                    ]
                ),
                GroupAction(
                    scoped=True,
                    actions=[
                        object_detector_launch_description
                    ]
                ),
                GroupAction(
                    scoped=True,
                    actions=[
                        detection_visualiser_launch_description
                    ]
                )
            ]
        )
    ])


