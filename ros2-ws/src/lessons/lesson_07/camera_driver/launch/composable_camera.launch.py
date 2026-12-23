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
    intra_process_comms = LaunchConfiguration("intra_process_comms")

    default_config = PathJoinSubstitution([
        FindPackageShare("camera_driver"),
        "config",
        "camera.yaml"
    ])

    intra_process_comms_param = ParameterValue(
        value=intra_process_comms,
        value_type=bool
    )

    camera_node = ComposableNode(
        package="camera_ros",
        plugin="camera::CameraNode",
        namespace=namespace,
        name=node_name,
        parameters=[params_file],
        extra_arguments=[
            {"use_intra_process_comms": intra_process_comms_param}
        ]
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value="/test"
        ),

        DeclareLaunchArgument(
            "container_fqn",
            default_value=""
        ),

        DeclareLaunchArgument(
            "node_name",
            default_value="camera_01"
        ),

        DeclareLaunchArgument(
            "params_file",
            default_value=default_config
        ),

        DeclareLaunchArgument(
            "intra_process_comms",
            default_value="true"
        ),

        LoadComposableNodes(
            target_container=container_fqn,
            composable_node_descriptions=[
                camera_node
            ]
        )
    ])