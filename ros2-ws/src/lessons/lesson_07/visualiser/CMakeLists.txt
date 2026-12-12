cmake_minimum_required(VERSION 3.20)
project(visualiser)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(vision_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(generate_parameter_library REQUIRED)
find_package(cv_bridge REQUIRED)
find_package(message_filters REQUIRED)
find_package(course_utils REQUIRED)
find_package(yaml_cpp_vendor REQUIRED)
find_package(yaml-cpp REQUIRED)

find_package(OpenCV REQUIRED COMPONENTS
  core
  imgproc
  imgcodecs
)

generate_parameter_library(visualiser_params
  config/visualiser_params.yaml
)

add_executable(visualiser
  src/main.cpp
  src/visualiser.cpp
)

target_include_directories(visualiser
  PRIVATE
    include
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(visualiser
  PRIVATE
    rclcpp::rclcpp
    ${sensor_msgs_TARGETS}
    ${vision_msgs_TARGETS}
    cv_bridge::cv_bridge
    message_filters::message_filters
    course_utils::course_utils
    visualiser_params
    yaml-cpp::yaml-cpp
    ${OpenCV_LIBS}
)

install(
  TARGETS visualiser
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
