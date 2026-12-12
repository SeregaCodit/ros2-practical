from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, GroupAction
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution

from launch_ros.actions import Node, PushROSNamespace
from launch_ros.substitutions import FindPackageShare

from robot_bringup.utils.launch_utils import LaunchDefaults, GraphNames

def generate_launch_description():
    params = LaunchConfiguration("params")
    namespace = LaunchConfiguration("namespace")

    default_params_file = PathJoinSubstitution([
        FindPackageShare("robot_bringup"),
        LaunchDefaults.config_dir,
        "subsystems.yaml"
    ])

    remaps = GraphNames(namespace)

    return LaunchDescription([
        DeclareLaunchArgument(
            "params",
            default_value=default_params_file,
            description="Sybsystem managers parameters YAML file"
        ),
        DeclareLaunchArgument(
            "namespace",
            default_value=LaunchDefaults.namespace,
            description="default root_namespace"
        ),

        GroupAction(
            actions=[
                PushROSNamespace(namespace),
                PushROSNamespace("subsystem"),

                Node(
                    package="process_manager",
                    executable="process_manager",
                    namespace="cv",
                    name="cv_system_manager",
                    remappings=[
                        ("~/trigger", remaps.cv_system_trigger),
                        ("~/process_state", remaps.cv_system_state)
                    ],
                    parameters=[params],
                    sigterm_timeout="25",
                    sigkill_timeout="6",
                    
                    output="screen"
                ),
            ]
        )
    ])