cmake_minimum_required(VERSION 3.16)
project(rm_sentry_bt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(behaviortree_cpp REQUIRED)

add_executable(sentry_bt
  src/main.cpp
  src/sentry_nodes.cpp
)

target_include_directories(sentry_bt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(sentry_bt PRIVATE BT::behaviortree_cpp)
target_compile_options(sentry_bt PRIVATE -Wall -Wextra)
