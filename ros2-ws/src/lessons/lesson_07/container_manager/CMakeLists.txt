cmake_minimum_required(VERSION 3.20)
project(container_manager)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rcl_interfaces REQUIRED)
find_package(composition_interfaces REQUIRED)
find_package(std_msgs REQUIRED)
find_package(system_interfaces REQUIRED)
find_package(course_utils REQUIRED)
find_package(generate_parameter_library REQUIRED)
find_package(yaml_cpp_vendor REQUIRED)
find_package(yaml-cpp REQUIRED)

generate_parameter_library(container_manager_params
  config/container_manager_params.yaml
)

add_executable(container_manager
  src/main.cpp
  src/container_manager.cpp
  src/component_client.cpp
  src/component_manifest.cpp
)

target_include_directories(container_manager
  PRIVATE
    include
)

target_link_libraries(container_manager
  PRIVATE
    rclcpp::rclcpp
    ament_index_cpp::ament_index_cpp
    ${rcl_interfaces_TARGETS}
    ${composition_interfaces_TARGETS}
    ${std_msgs_TARGETS}
    ${system_interfaces_TARGETS}
    course_utils::course_utils
    container_manager_params
    yaml-cpp::yaml-cpp
)

install(
  TARGETS container_manager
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
