cmake_minimum_required(VERSION 3.20)
project(arming_state_adapter)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(system_interfaces REQUIRED)
find_package(generate_parameter_library REQUIRED)
find_package(course_utils REQUIRED)

generate_parameter_library(arming_state_adapter_params
  config/arming_state_adapter_params.yaml
)

add_executable(arming_state_adapter
  src/arming_state_adapter.cpp
  src/main.cpp
)

target_include_directories(arming_state_adapter
  PRIVATE
    include
)

target_link_libraries(arming_state_adapter
  PRIVATE
  rclcpp::rclcpp
  ${std_msgs_TARGETS}
  ${system_interfaces_TARGETS}
  course_utils::course_utils
  arming_state_adapter_params
)

install(
  TARGETS arming_state_adapter
  DESTINATION lib/${PROJECT_NAME}
)

install(
  DIRECtORY launch config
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
