from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import PathJoinSubstitution, LaunchConfiguration

from launch_ros.actions import ComposableNodeContainer
from launch_ros.descriptions import ComposableNode
from launch_ros.parameter_descriptions import ParameterValue
from launch_ros. substitutions import FindPackageShare


def generate_launch_description():
    system_ns = LaunchConfiguration("system_ns")

    container_name = LaunchConfiguration("container_name")
    executor_type = LaunchConfiguration("executor_type")
    executor_threads = LaunchConfiguration("executor_threads")

    camera_node_name = LaunchConfiguration("camera_node_name")
    object_detector_node_name = LaunchConfiguration("object_detector_node_name")
    visualiser_node_name = LaunchConfiguration("visualiser_node_name")

    camera_params = LaunchConfiguration("camera_params")
    detector_params = LaunchConfiguration("object_detector_params")
    visualiser_params = LaunchConfiguration(
        "detection_visualiser_params"
    )

    camera = ComposableNode(
        package="camera_ros",
        plugin="camera::CameraNode",
        name=camera_node_name,
        namespace=system_ns,
        parameters=[camera_params],
        extra_arguments=[
            {"use_intra_process_comms": False}
        ]
    )

    detector = ComposableNode(
            package="object_detector",
            plugin="object_detector::ObjectDetector",
            name=object_detector_node_name,
            namespace=system_ns,
            parameters=[detector_params],
            remappings=[
                ("image_raw", [camera_node_name, "/image_raw"]),
                ("detection_result", "~/result")
            ],
            extra_arguments=[
                {"use_intra_process_comms": False}
            ]
        )

    visualiser = ComposableNode(
            package="visualiser",
            plugin="visualiser::DetectionVisualiser",
            name=visualiser_node_name,
            namespace=system_ns,
            parameters=[visualiser_params],
            remappings=[
                ("image_raw", [camera_node_name, "/image_raw"]),
                ("detection_result", [object_detector_node_name, "/result"]),
                ("processed_image", "~/processed_image")
            ],
            extra_arguments=[
                {"use_intra_process_comms": False}
            ]
        )

    container = ComposableNodeContainer(
        package="rclcpp_components",
        executable="component_container",
        name=container_name,
        namespace=system_ns,
        arguments=[
            "--executor-type", executor_type
        ],
        parameters=[
            {
                "thread_num" : ParameterValue(executor_threads, value_type=int)
            }
        ],
        composable_node_descriptions=[
            visualiser,
            detector,
            camera
        ],
        output="screen",
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "system_ns",
            default_value="cv",
            description="system namespace"
        ),

        # CONTAINER
        DeclareLaunchArgument(
            "container_name",
            default_value="cv_container"
        ),

        DeclareLaunchArgument(
            "executor_type",
            default_value="multi-threaded",
            choices=[
                "single-threaded",
                "multi-threaded",
                "events-cbg"
            ],
        ),

        DeclareLaunchArgument(
            "executor_threads",
            default_value="4"
        ),

        # NAMES
        DeclareLaunchArgument(
            "camera_node_name",
            default_value="camera_01"
        ),

        DeclareLaunchArgument(
            "object_detector_node_name",
            default_value="object_detector",
        ),

        DeclareLaunchArgument(
            "visualiser_node_name",
            default_value="visualiser",
        ),

        # PARAMS
        DeclareLaunchArgument(
            "camera_params",
            default_value=PathJoinSubstitution([
                FindPackageShare("camera_driver"),
                "config",
                "camera.yaml",
            ]),
        ),
        DeclareLaunchArgument(
            "object_detector_params",
            default_value=PathJoinSubstitution([
                FindPackageShare("object_detector"),
                "config",
                "object_detector.yaml",
            ]),
        ),
        DeclareLaunchArgument(
            "detection_visualiser_params",
            default_value=PathJoinSubstitution([
                FindPackageShare("visualiser"),
                "config",
                "visualiser.yaml",
            ]),
        ),

        container
    ])