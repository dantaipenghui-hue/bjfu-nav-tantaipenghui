from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    package_share = FindPackageShare('a_star_planner')
    default_map = PathJoinSubstitution([package_share, 'maps', 'RMUL.pgm'])
    default_rviz = PathJoinSubstitution([package_share, 'rviz', 'astar.rviz'])

    map_arg = DeclareLaunchArgument('map_pgm', default_value=default_map)
    start_x_arg = DeclareLaunchArgument('start_x', default_value='29')
    start_y_arg = DeclareLaunchArgument('start_y', default_value='175')
    goal_x_arg = DeclareLaunchArgument('goal_x', default_value='242')
    goal_y_arg = DeclareLaunchArgument('goal_y', default_value='41')
    resolution_arg = DeclareLaunchArgument('resolution', default_value='0.05')
    origin_x_arg = DeclareLaunchArgument('origin_x', default_value='-3.75')
    origin_y_arg = DeclareLaunchArgument('origin_y', default_value='-4.54')
    rviz_arg = DeclareLaunchArgument('rviz', default_value='false')

    a_star_node = Node(
        package='a_star_planner',
        executable='a_star_node',
        name='a_star_node',
        output='screen',
        parameters=[{
            'map_pgm': LaunchConfiguration('map_pgm'),
            'resolution': LaunchConfiguration('resolution'),
            'origin_x': LaunchConfiguration('origin_x'),
            'origin_y': LaunchConfiguration('origin_y'),
            'start_x': LaunchConfiguration('start_x'),
            'start_y': LaunchConfiguration('start_y'),
            'goal_x': LaunchConfiguration('goal_x'),
            'goal_y': LaunchConfiguration('goal_y'),
        }],
    )

    rviz_node = Node(
        package='rviz2',
        executable='rviz2',
        name='rviz2',
        arguments=['-d', default_rviz],
        condition=IfCondition(LaunchConfiguration('rviz')),
    )

    return LaunchDescription([
        map_arg, start_x_arg, start_y_arg, goal_x_arg, goal_y_arg,
        resolution_arg, origin_x_arg, origin_y_arg, rviz_arg,
        a_star_node, rviz_node,
    ])
