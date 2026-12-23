
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument,
    IncludeLaunchDescription,
)

from launch.launch_description_sources import (
    PythonLaunchDescriptionSource,
)

from launch.substitutions import (
    LaunchConfiguration,
    PathJoinSubstitution,
)

from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    system_ns = LaunchConfiguration("system_ns")
    # specify correspond container fqn in manager's config
    container_name = LaunchConfiguration("container_name")
    executor_type = LaunchConfiguration("executor_type")
    executor_threads = LaunchConfiguration("executor_threads")
    
    manager_name = LaunchConfiguration("manager_name")
    params_file = LaunchConfiguration("params_file")
    manager_trigger_topic = LaunchConfiguration("manager_trigger_topic")

    container = Node(
        package="rclcpp_components",
        executable="component_container",
        name=container_name,
        namespace=system_ns,
        arguments=[
            "--executor-type", executor_type,
        ],
        parameters=[
            {
                "thread_num": ParameterValue(
                    executor_threads,
                    value_type=int,
                )
            }
        ],
        output="screen",
    )

    manager = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            PathJoinSubstitution([
                FindPackageShare("container_manager"),
                "launch",
                "container_manager.launch.py",
            ])
        ),
        launch_arguments={
            "namespace": system_ns,
            "node_name": manager_name,
            "params_file": params_file,
            "trigger_topic": manager_trigger_topic,
        }.items(),
    )

    return LaunchDescription([
        DeclareLaunchArgument(
            "system_ns",
            default_value="cv",
        ),
        DeclareLaunchArgument(
            "container_name",
            default_value="component_container",
        ),
        DeclareLaunchArgument(
            "executor_type",
            default_value="multi-threaded",
        ),
        DeclareLaunchArgument(
            "executor_threads",
            default_value="4",
        ),
        DeclareLaunchArgument(
            "manager_name",
            default_value="container_manager",
        ),
        DeclareLaunchArgument(
            "params_file",
            default_value=PathJoinSubstitution([
                FindPackageShare("container_manager"),
                "config",
                "cv_container_manager.yaml",
            ]),
        ),
        DeclareLaunchArgument(
            "manager_trigger_topic",
            default_value="~/trigger"
        ),
        

        container,
        manager,
    ])
