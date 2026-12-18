from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, GroupAction
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution

from launch_ros.actions import Node, PushROSNamespace
from launch_ros.substitutions import FindPackageShare
from launch_ros.parameter_descriptions import ParameterValue

from robot_bringup.utils.launch_utils import LaunchDefaults, GraphNames, get_abs_name


def generate_launch_description():
    namespace = LaunchConfiguration("namespace")
    params = LaunchConfiguration("params")
    manifest = LaunchConfiguration("manifest")

    container_name = LaunchConfiguration("container_name")
    executor_type = LaunchConfiguration("executor_type")
    executor_threads = LaunchConfiguration("executor_threads")

    thread_num = ParameterValue(executor_threads, value_type=int)

    default_params_file = PathJoinSubstitution([
        FindPackageShare("robot_bringup"),
        LaunchDefaults.config_dir,
        "managed_containers.yaml"
    ])

    default_manifest_file = PathJoinSubstitution([
            FindPackageShare("robot_bringup"),
            LaunchDefaults.config_dir,
            "cv_components.manifest.yaml"
        ])

    remaps = GraphNames(namespace)

    container_fqn = [
        *get_abs_name(namespace, "subsystem/cv"),
        "/",
        container_name,
    ]

    container = Node(
        package="rclcpp_components",
        executable="component_container",
        name=container_name,
        arguments=[
            "--executor-type", executor_type,
        ],
        parameters=[
            {"thread_num": thread_num}
        ],
        output="screen",
    )

    manager = Node(
        package="container_manager",
        executable="container_manager",
        name="cv_system_manager",
        parameters=[
            params,
            {
                "container_name": container_fqn,
                "manifest_file": manifest 
            
            }
        ],
        remappings=[
            ("~/trigger", remaps.cv_system_trigger),
            ("~/state", remaps.cv_system_state)
        ],
        output="screen",
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value=LaunchDefaults.namespace,
            description="default root_namespace"
        ),
        DeclareLaunchArgument(
            "params",
            default_value=default_params_file
        ),
        DeclareLaunchArgument(
            "manifest",
            default_value=default_manifest_file
        ),
        DeclareLaunchArgument(
            "container_name",
            default_value="component_container"
        ),
        DeclareLaunchArgument(
            "executor_type",
            default_value="multi-threaded",
            choices=[
                "single-threaded",
                "multi-threaded",
                "events-cbg",
            ],
        ),
        DeclareLaunchArgument(
            "executor_threads",
            default_value="4",
        ),
        GroupAction(
            scoped=True,
            actions=[
                PushROSNamespace(namespace),
                PushROSNamespace("subsystem"),
                PushROSNamespace("cv"),

                container,
                manager
            ]
        )
    ])