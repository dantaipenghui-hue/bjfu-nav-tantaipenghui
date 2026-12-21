"""哨兵自主巡航闭环：Gazebo + Point-LIO + AMCL/Nav2 + 裁判模拟 + 行为树决策。"""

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

    package_share = get_package_share_directory('rm_bringup')
    nav2_params = os.path.join(package_share, 'config', 'nav2_tuned.yaml')
    slam_params = os.path.join(package_share, 'config', 'slam_toolbox_online.yaml')

    use_sim_time = LaunchConfiguration('use_sim_time')
    rviz = LaunchConfiguration('rviz')
    world = LaunchConfiguration('world')

    robot_description = ParameterValue(
        Command(['xacro ', os.path.join(bringup_share, 'urdf', 'sentry_robot_sim.xacro')]),
        value_type=str)

    gzserver = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(gazebo_share, 'launch', 'gzserver.launch.py')),
        launch_arguments={'world': world, 'verbose': 'false'}.items())

    spawn_robot = Node(
        package='gazebo_ros',
        executable='spawn_entity.py',
        arguments=[
            '-entity', 'sentry', '-topic', 'robot_description',
            '-x', '6.0', '-y', '0.5', '-z', '1.16', '-Y', '0.0',
            '-timeout', '120'],
        output='screen')

    robot_state_publisher = Node(
        package='robot_state_publisher',
        executable='robot_state_publisher',
        parameters=[{'robot_description': robot_description, 'use_sim_time': use_sim_time}])

    joint_state_publisher = Node(
        package='joint_state_publisher',
        executable='joint_state_publisher',
        parameters=[{'robot_description': robot_description, 'use_sim_time': use_sim_time}])

    point_lio = Node(
        package='point_lio',
        executable='pointlio_mapping',
        name='laserMapping',
        parameters=[
            os.path.join(bringup_share, 'config', 'simulation', 'pointlio_mid360_sim.yaml'),
            {
                'use_sim_time': use_sim_time,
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

    sim_bridge = ExecuteProcess(
        cmd=['python3', os.path.join(package_share, 'scripts', 'sim_bridge.py'),
             '--ros-args', '-p', 'use_sim_time:=true'],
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

    # 在线 SLAM：slam_toolbox 提供 map->odom，Nav2 使用实时地图，无需预先对齐地图
    slam = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(get_package_share_directory('slam_toolbox'), 'launch',
                         'online_async_launch.py')),
        launch_arguments={
            'slam_params_file': slam_params,
            'use_sim_time': use_sim_time,
        }.items())

    navigation = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(os.path.join(nav2_share, 'launch', 'navigation_launch.py')),
        launch_arguments={
            'use_sim_time': use_sim_time,
            'params_file': nav2_params,
            'autostart': 'true',
            'use_composition': 'False',
        }.items())

    referee_mock = Node(
        package='rm_referee_mock',
        executable='referee_mock_node',
        name='referee_mock_node',
        parameters=[{
            'use_sim_time': use_sim_time,
            'auto_start_sec': 2.0,
            'ambush_sec': 6.0,
            'ambush_hp': 25,
        }],
        output='screen')

    decision = Node(
        package='rm_decision',
        executable='sentry_decision_node',
        name='sentry_decision_node',
        parameters=[{'use_sim_time': use_sim_time, 'tick_ms': 50}],
        output='screen')

    rviz_node = Node(
        package='rviz2',
        executable='rviz2',
        arguments=['-d', os.path.join(nav2_share, 'rviz', 'nav2_default_view.rviz')],
        parameters=[{'use_sim_time': use_sim_time}],
        condition=IfCondition(rviz),
        output='screen')

    return LaunchDescription([
        DeclareLaunchArgument(
            'use_sim_time', default_value='true', description='使用 Gazebo 仿真时间'),
        DeclareLaunchArgument(
            'rviz', default_value='false', description='是否启动 RViz2'),
        DeclareLaunchArgument(
            'world',
            default_value=os.path.join(
                pb_share, 'world', 'RMUL2024_world', 'RMUL2024_world.world'),
            description='Gazebo 世界文件'),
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
        TimerAction(period=3.0, actions=[spawn_robot]),
        point_lio,
        sim_bridge,
        scan_node,
        slam,
        TimerAction(period=8.0, actions=[navigation]),
        TimerAction(period=18.0, actions=[referee_mock, decision]),
        rviz_node,
    ])
