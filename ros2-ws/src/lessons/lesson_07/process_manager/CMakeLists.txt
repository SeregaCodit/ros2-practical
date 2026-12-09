cmake_minimum_required(VERSION 3.20)
project(process_manager)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(system_interfaces REQUIRED)
find_package(course_utils REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(vision_msgs REQUIRED)
find_package(generate_parameter_library REQUIRED)

generate_parameter_library(process_manager_params
  config/process_manager_params.yaml
)

add_executable(process_manager
  src/process_father.cpp
  src/process_manager.cpp
  src/main.cpp
)

target_include_directories(process_manager
  PRIVATE
    include
)

target_link_libraries(process_manager
  PRIVATE
    rclcpp::rclcpp
    ${sensor_msgs_TARGETS}
    ${vision_msgs_TARGETS}
    system_interfaces::system_interfaces
    course_utils::course_utils
    process_manager_params
)

install(
  TARGETS process_manager
  DESTINATION lib/${PROJECT_NAME}
)

install(
  DIRECTORY config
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
