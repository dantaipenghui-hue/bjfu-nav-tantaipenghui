cmake_minimum_required(VERSION 3.8)
project(rm_bringup)

find_package(ament_cmake REQUIRED)

install(DIRECTORY launch config maps scripts
  DESTINATION share/${PROJECT_NAME}
)
install(PROGRAMS
  scripts/sim_bridge.py
  scripts/record_loop.py
  scripts/render_loop_gif.py
  DESTINATION lib/${PROJECT_NAME}
)

ament_package()
