cmake_minimum_required(VERSION 3.8)
project(a_star_planner)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(visualization_msgs REQUIRED)

add_library(a_star_core
  src/a_star_planner.cpp
  src/map_io.cpp
)
target_include_directories(a_star_core PUBLIC include)

add_executable(a_star_demo src/a_star_demo.cpp)
target_link_libraries(a_star_demo a_star_core)

add_executable(a_star_node src/a_star_node.cpp)
target_link_libraries(a_star_node a_star_core)
ament_target_dependencies(a_star_node
  rclcpp
  nav_msgs
  geometry_msgs
  visualization_msgs
)

install(TARGETS a_star_demo a_star_node
  DESTINATION lib/${PROJECT_NAME}
)
install(DIRECTORY launch maps rviz
  DESTINATION share/${PROJECT_NAME}
)

ament_package()
