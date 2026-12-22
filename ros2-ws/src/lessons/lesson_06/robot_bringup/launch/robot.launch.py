from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription, GroupAction
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution, EqualsSubstitution
from launch.launch_description_sources import PythonLaunchDescriptionSource

from launch_ros.substitutions import FindPackageShare

from robot_bringup.utils.launch_utils import LaunchDefaults

def generate_launch_description():
    robot_ns = LaunchConfiguration("robot_ns")

    cv_manager_type = LaunchConfiguration("cv_manager_type")
        
    actions_params = LaunchConfiguration("actions_params")
    hardware_params = LaunchConfiguration("hardware_params")
    interfaces_params = LaunchConfiguration("interfaces_params")
    safety_params = LaunchConfiguration("safety_params")
    subsystems_params = LaunchConfiguration("subsystems_params")
    cv_container_params = LaunchConfiguration("cv_container_params")
    cv_lifecycle_params = LaunchConfiguration("cv_lifecycle_params")
    cv_manifest = LaunchConfiguration("cv_manifest")
    cv_detector_params = LaunchConfiguration("cv_detector_params")
    cv_intra_process_comms = LaunchConfiguration("cv_intra_process_comms")

    package_share = FindPackageShare("robot_bringup")

    launch_dir = PathJoinSubstitution([package_share, "launch"])

    def get_default_params(filename: str) -> PathJoinSubstitution:
        return PathJoinSubstitution([
            package_share,
            LaunchDefaults.config_dir,
            filename
        ])

    def include_launch(
        filename: str,
        params: LaunchConfiguration,
        condition=None,
        extra_arguments=None,
    ) -> GroupAction:

        arguments = {
            "params": params,
            "namespace": robot_ns,
        }

        if extra_arguments:
            arguments.update(extra_arguments)

        return GroupAction(
            scoped=True,
            condition=condition,
            actions=[
                IncludeLaunchDescription(
                    PythonLaunchDescriptionSource(
                        PathJoinSubstitution([
                            launch_dir,
                            filename,
                        ])
                    ),
                    launch_arguments=arguments.items(),
                )
            ],
        )
    
        

    return LaunchDescription([
        DeclareLaunchArgument(
            "robot_ns",
            default_value=LaunchDefaults.namespace,
            description="robot namespace"
        ),
        DeclareLaunchArgument(
            "cv_manager_type",
            default_value="process",
            choices=[
                "process",
                "container",
                "lifecycle"
            ],
            description="CV subsystem management backend"
        ),
        DeclareLaunchArgument(
            "actions_params",
            default_value=get_default_params("actions.yaml"),
            description="Params configuration for actions subsystem"
        ),
        DeclareLaunchArgument(
            "hardware_params",
            default_value=get_default_params("hardware.yaml"),
            description="Params configuration for hardware subsystem"
        ),
        DeclareLaunchArgument(
            "interfaces_params",
            default_value=get_default_params("interfaces.yaml"),
            description="Params configuration for interfaces subsystem"
        ),
        DeclareLaunchArgument(
            "safety_params",
            default_value=get_default_params("safety.yaml"),
            description="Params configuration for safety subsystem"
        ),
        DeclareLaunchArgument(
            "subsystems_params",
            default_value=get_default_params("subsystems.yaml"),
            description="Params configuration for subsystems managment subsystem"
        ),
        DeclareLaunchArgument(
            "cv_container_params",
            default_value=get_default_params("managed_containers.yaml"),
            description="Params configuration for cv managed_container subsystem"
        ),

        DeclareLaunchArgument(
            "cv_lifecycle_params",
            default_value=get_default_params("managed_lifecycle.yaml"),
            description=("Parameters for CV lifecycle management"),
        ),

        DeclareLaunchArgument(
            "cv_manifest",
            default_value=get_default_params("cv_components.manifest.yaml"),
        ),

        DeclareLaunchArgument(
            "cv_detector_params",
            default_value=PathJoinSubstitution([
                FindPackageShare("object_detector"),
                "config",
                "object_detector.yaml",
            ]),
        ),

        DeclareLaunchArgument(
            "cv_intra_process_comms",
            default_value="true",
            choices=[
                "true",
                "false",
            ],
        ),

        include_launch("hardware.launch.py", params=hardware_params),
        include_launch("safety.launch.py", params=safety_params),
        include_launch("interfaces.launch.py", params=interfaces_params),
        include_launch("actions.launch.py", params=actions_params),

        include_launch(
            "subsystem_control.launch.py",
            params=subsystems_params,
            condition=IfCondition(
                EqualsSubstitution(cv_manager_type, "process")
            ),
        ),

        include_launch(
            "cv_managed_container.launch.py",
            params=cv_container_params,
            condition=IfCondition(
                EqualsSubstitution(
                    cv_manager_type,
                    "container"
                )
            ),
            extra_arguments={
                "manifest": cv_manifest,
            },
        ),

        include_launch(
            "cv_managed_lifecycle.launch.py",
            params=cv_lifecycle_params,
            condition=IfCondition(
                EqualsSubstitution(
                    cv_manager_type,
                    "lifecycle"
                )
            ),
            extra_arguments={
                "detector_params": cv_detector_params,
                "intra_process_comms": cv_intra_process_comms,
            },
        ),

    ])