"""无界面启动 RMUL Gazebo 仿真与 Point-LIO，用于采集点云地图。

用法:
  ros2 launch <本文件>  # 结束后在 point_lio 源码目录 PCD/scans.pcd 得到点云
"""

import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument, ExecuteProcess, IncludeLaunchDescription,
    SetEnvironmentVariable)
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import Command, LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue


def generate_launch_description():
    pb_share = get_package_share_directory('pb_rm_simulation')
    bringup_share = get_package_share_directory('rm_nav_bringup')
    gazebo_share = get_package_share_directory('gazebo_ros')

    world = os.path.join(pb_share, 'world', 'RMUL2024_world', 'RMUL2024_world.world')
    pointlio_config = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), '..', 'config',
        'pointlio_mid360_sim_save.yaml')
    urdf = os.path.join(bringup_share, 'urdf', 'sentry_robot_sim.xacro')
    robot_description = ParameterValue(Command(['xacro ', urdf]), value_type=str)

    # 只改 pcd_save_en，其余沿用 rm_nav_bringup 的仿真参数。
    pointlio_params = pointlio_config

    gzserver = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(gazebo_share, 'launch', 'gzserver.launch.py')),
        launch_arguments={'world': world, 'verbose': 'false'}.items())

    spawn_robot = Node(
        package='gazebo_ros',
        executable='spawn_entity.py',
        arguments=[
            '-entity', 'sentry', '-topic', 'robot_description',
            '-x', '6.0', '-y', '0.5', '-z', '1.16', '-Y', '0.0'],
        output='screen')

    robot_state_publisher = Node(
        package='robot_state_publisher',
        executable='robot_state_publisher',
        parameters=[{'robot_description': robot_description, 'use_sim_time': True}],
        output='screen')

    joint_state_publisher = Node(
        package='joint_state_publisher',
        executable='joint_state_publisher',
        parameters=[{'robot_description': robot_description, 'use_sim_time': True}],
        output='screen')

    point_lio = Node(
        package='point_lio',
        executable='pointlio_mapping',
        name='laserMapping',
        parameters=[
            pointlio_params,
            {
                'use_sim_time': True,
                'use_imu_as_input': False,
                'prop_at_freq_of_imu': True,
                'check_satu': False,
                'init_map_size': 10,
                'point_filter_num': 3,
                'space_down_sample': True,
                'filter_size_surf': 0.5,
                'filter_size_map': 0.5,
                'ivox_nearby_type': 26,
                'runtime_pos_log_enable': False,
            },
        ],
        output='screen')

    rviz = Node(
        package='rviz2',
        executable='rviz2',
        arguments=['-d', os.path.join(bringup_share, 'rviz', 'pointlio.rviz')],
        condition=IfCondition(LaunchConfiguration('rviz')),
        output='screen')

    bridge_script = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), '..', 'tools', 'sim_bridge.py')
    sim_bridge = ExecuteProcess(
        cmd=['python3', bridge_script, '--ros-args', '-p', 'use_sim_time:=true'],
        output='screen')

    return LaunchDescription([
        DeclareLaunchArgument('rviz', default_value='false'),
        SetEnvironmentVariable(
            'GAZEBO_MODEL_PATH',
            os.pathsep.join([
                os.path.join(pb_share, 'world'),
                os.path.join(pb_share, 'meshes'),
            ])),
        SetEnvironmentVariable('GAZEBO_MODEL_DATABASE_URI', ''),
        SetEnvironmentVariable(
            'GAZEBO_PLUGIN_PATH',
            os.path.join(pb_share, 'meshes', 'obstacles', 'obstacle_plugin', 'lib')),
        gzserver,
        robot_state_publisher,
        joint_state_publisher,
        spawn_robot,
        point_lio,
        sim_bridge,
        rviz,
    ])
