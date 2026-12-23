from launch import LaunchDescription, LaunchContext

from launch.actions import (
    DeclareLaunchArgument,
    GroupAction,
    IncludeLaunchDescription,
    OpaqueFunction,
)

from launch.substitutions import (
    LaunchConfiguration,
    PathJoinSubstitution,
)

from launch.launch_description_sources import (
    PythonLaunchDescriptionSource,
)

from launch_ros.actions import Node

from launch_ros.substitutions import FindPackageShare

from robot_bringup.utils.launch_utils import (
    LaunchDefaults,
    GraphNames,
)


def include_component(
    package: str,
    launch_file: str,
    arguments: dict,
) -> GroupAction:

    return GroupAction(
        scoped=True,
        actions=[
            IncludeLaunchDescription(
                PythonLaunchDescriptionSource(
                    PathJoinSubstitution([
                        FindPackageShare(package),
                        "launch",
                        launch_file,
                    ])
                ),
                launch_arguments=arguments.items(),
            )
        ],
    )


def launch_setup(context: LaunchContext):

    namespace = LaunchConfiguration(
        "namespace"
    ).perform(context).strip("/")

    params = LaunchConfiguration(
        "params"
    ).perform(context)

    container_name = LaunchConfiguration(
        "container_name"
    ).perform(context)

    executor_type = LaunchConfiguration(
        "executor_type"
    ).perform(context)

    executor_threads = int(
        LaunchConfiguration(
            "executor_threads"
        ).perform(context)
    )

    detector_params = LaunchConfiguration(
        "detector_params"
    ).perform(context)

    intra_process_comms = LaunchConfiguration(
        "intra_process_comms"
    ).perform(context)

    if not namespace:
        raise ValueError(
            "Robot namespace cannot be empty"
        )

    if executor_threads <= 0:
        raise ValueError(
            "executor_threads must be greater than zero"
        )

    remaps = GraphNames(namespace)

    # CV namespace
    cv_namespace = f"/{namespace}/subsystem/cv"

    # Component names
    camera_name = "camera_01"
    detector_name = "object_detector"
    visualiser_name = "visualiser"

    # Fully qualified names
    container_fqn = (
        f"{cv_namespace}/{container_name}"
    )

    camera_fqn = (
        f"{cv_namespace}/{camera_name}"
    )

    detector_fqn = (
        f"{cv_namespace}/{detector_name}"
    )

    visualiser_fqn = (
        f"{cv_namespace}/{visualiser_name}"
    )

    # CV topics
    image_topic = f"{camera_fqn}/image_raw"

    detection_results_topic = (
        f"{detector_fqn}/result"
    )

    # --------------------------------------------------
    # COMPONENT CONTAINER
    # --------------------------------------------------

    container = Node(
        package="rclcpp_components",
        executable="component_container",
        namespace=cv_namespace,
        name=container_name,
        arguments=[
            "--executor-type",
            executor_type,
        ],
        parameters=[
            {
                "thread_num": executor_threads,
            }
        ],
        output="screen",
    )

    # --------------------------------------------------
    # CAMERA
    # --------------------------------------------------

    camera = include_component(
        package="camera_driver",
        launch_file="composable_camera.launch.py",
        arguments={
            "container_fqn": container_fqn,
            "namespace": cv_namespace,
            "node_name": camera_name,
            "intra_process_comms": intra_process_comms,
        },
    )

    # --------------------------------------------------
    # LIFECYCLE OBJECT DETECTOR
    # --------------------------------------------------

    detector = include_component(
        package="object_detector",
        launch_file="lifecycle_object_detector.launch.py",
        arguments={
            "container_fqn": container_fqn,
            "namespace": cv_namespace,
            "node_name": detector_name,
            "image_topic": image_topic,
            "params_file": detector_params,
            "intra_process_comms": intra_process_comms,
        },
    )

    # --------------------------------------------------
    # LIFECYCLE DETECTION VISUALISER
    # --------------------------------------------------

    visualiser = include_component(
        package="visualiser",
        launch_file=(
            "lifecycle_detection_visualiser.launch.py"
        ),
        arguments={
            "container_fqn": container_fqn,
            "namespace": cv_namespace,
            "node_name": visualiser_name,
            "image_topic": image_topic,
            "detection_results_topic": (
                detection_results_topic
            ),
            "intra_process_comms": intra_process_comms,
        },
    )

    # --------------------------------------------------
    # LIFECYCLE MANAGER
    # --------------------------------------------------

    manager = Node(
        package="lifecycle_manager",
        executable="lifecycle_manager",
        namespace=cv_namespace,
        name="cv_system_manager",
        parameters=[
            params,
            {
                "managed_nodes": [
                    visualiser_fqn,
                    detector_fqn,
                ],
            },
        ],
        remappings=[
            (
                "~/trigger",
                remaps.cv_system_trigger,
            ),
            (
                "~/state",
                remaps.cv_system_state,
            ),
        ],
        output="screen",
    )

    return [
        container,
        camera,
        detector,
        visualiser,
        manager,
    ]


def generate_launch_description():

    default_params_file = PathJoinSubstitution([
        FindPackageShare("robot_bringup"),
        LaunchDefaults.config_dir,
        "managed_lifecycle.yaml",
    ])

    return LaunchDescription([

        DeclareLaunchArgument(
            "namespace",
            default_value=LaunchDefaults.namespace,
            description="Robot root namespace",
        ),

        DeclareLaunchArgument(
            "params",
            default_value=default_params_file,
            description="Lifecycle manager parameters",
        ),

        DeclareLaunchArgument(
            "detector_params",
            default_value=PathJoinSubstitution([
                FindPackageShare("object_detector"),
                "config",
                "object_detector.yaml",
            ]),
        ),

        DeclareLaunchArgument(
            "container_name",
            default_value="component_container",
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

        DeclareLaunchArgument(
            "intra_process_comms",
            default_value="true",
            choices=[
                "true",
                "false",
            ],
        ),

        OpaqueFunction(
            function=launch_setup,
        ),
    ])