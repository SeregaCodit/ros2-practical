from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution

from launch_ros.actions import LoadComposableNodes
from launch_ros.descriptions import ComposableNode
from launch_ros.parameter_descriptions import ParameterValue
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    container_fqn = LaunchConfiguration("container_fqn")
    namespace = LaunchConfiguration("namespace")
    node_name = LaunchConfiguration("node_name")
    params_file = LaunchConfiguration("params_file")
    image_topic = LaunchConfiguration("image_topic")
    detection_results_topic = LaunchConfiguration("detection_results_topic")
    intra_process_comms = LaunchConfiguration("intra_process_comms")

    default_config = PathJoinSubstitution([
        FindPackageShare("visualiser"),
        "config",
        "visualiser.yaml"
    ])

    intra_process_comms_param = ParameterValue(
        value=intra_process_comms,
        value_type=bool
    )

    object_detector_node = ComposableNode(
        package="visualiser",
        plugin="visualiser::LifecycleDetectionVisualiser",
        namespace=namespace,
        name=node_name,
        parameters=[params_file],
        remappings=[
            ("image_raw", image_topic),
            ("detection_result", detection_results_topic),
            ("processed_image", "~/processed_image")
        ],
        extra_arguments=[
            {"use_intra_process_comms": intra_process_comms_param}
        ]
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value=""
        ),

        DeclareLaunchArgument(
            "container_fqn",
            default_value=""
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="visualiser"
        ),

        DeclareLaunchArgument(
            "params_file",
            default_value=default_config
        ),

        DeclareLaunchArgument(
            "image_topic",
            default_value="camera_01/image_raw"
        ),

        DeclareLaunchArgument(
            "detection_results_topic",
            default_value="object_detector/result"
        ),

        DeclareLaunchArgument(
            "intra_process_comms",
            default_value="true"
        ),

        LoadComposableNodes(
            target_container=container_fqn,
            composable_node_descriptions=[
                object_detector_node
            ]
        )
    ])