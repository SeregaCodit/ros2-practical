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

add_executable(object_detector
  src/main.cpp
  src/ncnn_detector.cpp
  src/object_detector.cpp
  src/detector_metrics.cpp
)

target_include_directories(object_detector
  PRIVATE
    include
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(object_detector
  PRIVATE
    rclcpp::rclcpp
    ${sensor_msgs_TARGETS}
    ${vision_msgs_TARGETS}
    cv_bridge::cv_bridge
    ncnn
    ${OpenCV_LIBS}
    object_detector_params
    course_utils::course_utils
    Threads::Threads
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
