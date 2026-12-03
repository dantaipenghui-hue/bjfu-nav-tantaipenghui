"""Gazebo 动态障碍场景 + Point-LIO 里程计 + AMCL + Nav2 导航演示。"""

import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument, ExecuteProcess, IncludeLaunchDescription,
    SetEnvironmentVariable, TimerAction)
from launch.conditions import IfCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import Command, LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue


def generate_launch_description():
    pb_share = get_package_share_directory('pb_rm_simulation')
    bringup_share = get_package_share_directory('rm_nav_bringup')
    gazebo_share = get_package_share_directory('gazebo_ros')
    nav2_share = get_package_share_directory('nav2_bringup')

    world = os.path.join(
        pb_share, 'world', 'RMUL2024_world',
        'RMUL2024_world_dynamic_obstacles.world')
    urdf = os.path.join(bringup_share, 'urdf', 'sentry_robot_sim.xacro')
    robot_description = ParameterValue(Command(['xacro ', urdf]), value_type=str)

    pointlio_config = os.path.join(
        bringup_share, 'config', 'simulation', 'pointlio_mid360_sim.yaml')
    nav2_params = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), '..', 'config', 'nav2_tuned.yaml')
    map_yaml = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), '..', 'maps', 'RMUL_slam.yaml')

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
        parameters=[{'robot_description': robot_description, 'use_sim_time': True}])

    joint_state_publisher = Node(
        package='joint_state_publisher',
        executable='joint_state_publisher',
        parameters=[{'robot_description': robot_description, 'use_sim_time': True}])

    point_lio = Node(
        package='point_lio',
        executable='pointlio_mapping',
        name='laserMapping',
        parameters=[
            pointlio_config,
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

    bridge_script = os.path.join(
        os.path.dirname(os.path.abspath(__file__)), '..', 'tools', 'sim_bridge.py')
    sim_bridge = ExecuteProcess(
        cmd=['python3', bridge_script, '--ros-args', '-p', 'use_sim_time:=true'],
        output='screen')

    scan_node = Node(
        package='pointcloud_to_laserscan',
        executable='pointcloud_to_laserscan_node',
        name='pointcloud_to_laserscan',
        remappings=[('cloud_in', '/livox/lidar/pointcloud'), ('scan', '/scan')],
        parameters=[{
            'target_frame': 'livox_frame',
            'transform_tolerance': 0.02,
            'min_height': 0.0,
            'max_height': 1.5,
            'angle_min': -3.14159,
            'angle_max': 3.14159,
            'angle_increment': 0.0087,
            'scan_time': 0.1,
            'range_min': 0.45,
            'range_max': 10.0,
            'use_inf': True,
        }],
        output='screen')

    navigation = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(nav2_share, 'launch', 'bringup_launch.py')),
        launch_arguments={
            'map': map_yaml,
            'use_sim_time': 'true',
            'params_file': nav2_params,
            'autostart': 'true',
            'use_composition': 'False',
        }.items())

    rviz = Node(
        package='rviz2',
        executable='rviz2',
        arguments=['-d', os.path.join(nav2_share, 'rviz', 'nav2_default_view.rviz')],
        condition=IfCondition(LaunchConfiguration('rviz')),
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
        scan_node,
        TimerAction(period=8.0, actions=[navigation]),
        rviz,
    ])
