#!/usr/bin/env python3
"""把 Point-LIO 的里程计转成 odom->base_link TF，并把 /cmd_vel 转发给 Gazebo 底盘。

Point-LIO 发布 /Odometry（父帧 camera_init、子帧 body），而 Gazebo 底盘订阅
/cmd_vel_chassis；这里做一层最小桥接，避免依赖原仓库的云台补偿节点。
"""

import rclpy
from geometry_msgs.msg import TransformStamped, Twist
from nav_msgs.msg import Odometry
from rclpy.node import Node
from tf2_ros import StaticTransformBroadcaster, TransformBroadcaster


class SimBridge(Node):
    def __init__(self):
        super().__init__('sim_bridge')
        self.declare_parameter('odom_topic', '/aft_mapped_to_init')
        self.declare_parameter('cmd_vel_topic', '/cmd_vel')
        self.declare_parameter('chassis_cmd_topic', '/cmd_vel_chassis')
        self.declare_parameter('odom_frame', 'odom')
        self.declare_parameter('base_frame', 'base_link')

        self.odom_frame = self.get_parameter('odom_frame').value
        self.base_frame = self.get_parameter('base_frame').value
        self.latest_pose = None

        self.tf_broadcaster = TransformBroadcaster(self)
        self.static_broadcaster = StaticTransformBroadcaster(self)

        static = TransformStamped()
        static.header.stamp = self.get_clock().now().to_msg()
        static.header.frame_id = self.odom_frame
        static.child_frame_id = 'camera_init'
        static.transform.rotation.w = 1.0
        self.static_broadcaster.sendTransform(static)

        self.create_subscription(
            Odometry, self.get_parameter('odom_topic').value, self.on_odom, 10)
        self.chassis_pub = self.create_publisher(
            Twist, self.get_parameter('chassis_cmd_topic').value, 10)
        self.create_subscription(
            Twist, self.get_parameter('cmd_vel_topic').value, self.on_cmd_vel, 10)
        self.create_timer(0.05, self.publish_tf)

        self.get_logger().info(
            f'桥接 {self.get_parameter("odom_topic").value} -> TF '
            f'{self.odom_frame}->{self.base_frame}; '
            f'{self.get_parameter("cmd_vel_topic").value} -> '
            f'{self.get_parameter("chassis_cmd_topic").value}')

    def on_odom(self, msg: Odometry):
        self.latest_pose = msg.pose.pose

    def on_cmd_vel(self, msg: Twist):
        self.chassis_pub.publish(msg)

    def publish_tf(self):
        if self.latest_pose is None:
            return
        transform = TransformStamped()
        transform.header.stamp = self.get_clock().now().to_msg()
        transform.header.frame_id = self.odom_frame
        transform.child_frame_id = self.base_frame
        transform.transform.translation.x = self.latest_pose.position.x
        transform.transform.translation.y = self.latest_pose.position.y
        transform.transform.translation.z = 0.0
        transform.transform.rotation = self.latest_pose.orientation
        self.tf_broadcaster.sendTransform(transform)


def main():
    rclpy.init()
    node = SimBridge()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == '__main__':
    main()
