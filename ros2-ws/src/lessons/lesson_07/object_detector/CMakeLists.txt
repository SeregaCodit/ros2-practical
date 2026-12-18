cmake_minimum_required(VERSION 3.20)
project(object_detector)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_components REQUIRED)
find_package(rclcpp_lifecycle REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(vision_msgs REQUIRED)
find_package(cv_bridge REQUIRED)
find_package(course_utils REQUIRED)
find_package(Threads REQUIRED)
find_package(generate_parameter_library REQUIRED)

find_package(OpenCV
 REQUIRED COMPONENTS core imgproc
)
find_package(ncnn
 CONFIG REQUIRED
)

generate_parameter_library(object_detector_params
  config/object_detector_params.yaml
)

add_library( object_detector_component SHARED
  src/ncnn_detector.cpp
  src/object_detector_core.cpp
  src/object_detector.cpp
  src/lifecycle_object_detector.cpp
  src/detector_metrics.cpp
  src/register_component.cpp
)

target_include_directories(object_detector_component
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(object_detector_component
  PUBLIC
    rclcpp::rclcpp
    rclcpp_lifecycle::rclcpp_lifecycle
    ${sensor_msgs_TARGETS}
    ${vision_msgs_TARGETS}
    object_detector_params
    ncnn
    ${OpenCV_LIBS}

  PRIVATE
    rclcpp_components::component
    cv_bridge::cv_bridge
    course_utils::course_utils
    Threads::Threads
)

rclcpp_components_register_nodes(
  object_detector_component
  "object_detector::ObjectDetector"
  "object_detector::LifecycleObjectDetector"
)

# standalone executable
add_executable(object_detector
  src/main.cpp
)

target_link_libraries(object_detector
  PRIVATE
    object_detector_component
)

# INSTALLLATION
install(
  TARGETS object_detector_component
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)

install(
  TARGETS object_detector
  DESTINATION lib/${PROJECT_NAME}
)

install(
  DIRECTORY launch config
  DESTINATION share/${PROJECT_NAME}
)
if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  # the following line skips the linter which checks for copyrights
  # comment the line when a copyright and license is added to all source files
  set(ament_cmake_copyright_FOUND TRUE)
  # the following line skips cpplint (only works in a git repo)
  # comment the line when this package is in a git repo and when
  # a copyright and license is added to all source files
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
