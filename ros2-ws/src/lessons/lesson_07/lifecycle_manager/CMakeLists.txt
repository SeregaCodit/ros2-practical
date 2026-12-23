cmake_minimum_required(VERSION 3.20)
project(lifecycle_manager)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(lifecycle_msgs REQUIRED)
find_package(std_msgs REQUIRED)
find_package(course_utils REQUIRED)
find_package(system_interfaces REQUIRED)
find_package(generate_parameter_library REQUIRED)


generate_parameter_library(lifecycle_manager_params
  config/lifecycle_manager_params.yaml
)

add_executable(lifecycle_manager
  src/main.cpp
  src/lifecycle_manager.cpp
  src/lifecycle_client.cpp
)


target_include_directories(lifecycle_manager
  PRIVATE
    include
)


target_link_libraries(lifecycle_manager
  PRIVATE
    rclcpp::rclcpp
    ${lifecycle_msgs_TARGETS}
    ${std_msgs_TARGETS}
    ${system_interfaces_TARGETS}
    course_utils::course_utils
    lifecycle_manager_params
)


install(
  TARGETS lifecycle_manager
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
