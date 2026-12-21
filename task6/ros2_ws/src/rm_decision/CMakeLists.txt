cmake_minimum_required(VERSION 3.8)
project(rm_decision)

# BehaviorTree.CPP 4.x 装在 ~/.local（见 README 的依赖步骤）
list(APPEND CMAKE_PREFIX_PATH "$ENV{HOME}/.local")

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclcpp_action REQUIRED)
find_package(std_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(nav2_msgs REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(rm_referee_mock REQUIRED)
find_package(behaviortree_cpp REQUIRED)

add_executable(sentry_decision_node
  src/main.cpp
  src/sentry_decision_node.cpp
  src/bt_nodes.cpp
)
target_include_directories(sentry_decision_node PRIVATE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
ament_target_dependencies(sentry_decision_node
  rclcpp
  rclcpp_action
  std_msgs
  geometry_msgs
  nav2_msgs
  ament_index_cpp
  rm_referee_mock
)
target_link_libraries(sentry_decision_node BT::behaviortree_cpp)

install(TARGETS sentry_decision_node
  DESTINATION lib/${PROJECT_NAME}
)
install(DIRECTORY config
  DESTINATION share/${PROJECT_NAME}
)
install(DIRECTORY include/
  DESTINATION include
)

ament_package()
