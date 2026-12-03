#!/usr/bin/env python3
"""按固定动作采集 Point-LIO 建图数据：原地旋转 + 短距离往返。

所有动作都基于 /Odometry 反馈，避免 Gazebo 实时率变化导致距离不准。
"""

import csv
import math
import time

import rclpy
from geometry_msgs.msg import Twist
from nav_msgs.msg import Odometry
from rclpy.node import Node


def yaw_from_quaternion(q) -> float:
    return math.atan2(
        2.0 * (q.w * q.z + q.x * q.y),
        1.0 - 2.0 * (q.y * q.y + q.z * q.z))


class MappingDriver(Node):
    def __init__(self):
        super().__init__('mapping_driver')
        self.pose = None
        self.samples = []
        self.pub = self.create_publisher(Twist, '/cmd_vel', 10)
        self.create_subscription(Odometry, '/aft_mapped_to_init', self.on_odom, 10)
        self.last_sample = 0.0
        self.get_logger().info('等待 /Odometry ...')
        while rclpy.ok() and self.pose is None:
            rclpy.spin_once(self, timeout_sec=0.2)
        if self.pose is None:
            raise RuntimeError('未收到 /Odometry，Point-LIO 是否已启动？')
        self.get_logger().info('收到里程计，开始采集')

    def on_odom(self, msg: Odometry):
        self.pose = msg.pose.pose
        now = time.monotonic()
        if now - self.last_sample > 0.1:
            self.last_sample = now
            self.samples.append((
                now, self.pose.position.x, self.pose.position.y,
                yaw_from_quaternion(self.pose.orientation)))

    def stop(self):
        self.pub.publish(Twist())
        for _ in range(10):
            rclpy.spin_once(self, timeout_sec=0.02)

    def spin(self, target_angle: float, speed: float = 0.6, timeout: float = 40.0):
        start_yaw = yaw_from_quaternion(self.pose.orientation)
        accumulated = 0.0
        previous = start_yaw
        direction = 1.0 if target_angle > 0 else -1.0
        msg = Twist()
        msg.angular.z = direction * speed
        deadline = time.monotonic() + timeout
        while rclpy.ok() and abs(accumulated) < abs(target_angle):
            if time.monotonic() > deadline:
                self.get_logger().warn('旋转超时，提前结束')
                break
            self.pub.publish(msg)
            rclpy.spin_once(self, timeout_sec=0.05)
            current = yaw_from_quaternion(self.pose.orientation)
            delta = math.atan2(math.sin(current - previous), math.cos(current - previous))
            accumulated += delta
            previous = current
        self.stop()
        self.get_logger().info(f'旋转完成: {math.degrees(accumulated):.0f}°')

    def move(self, distance: float, axis: str = 'x', speed: float = 0.3, timeout: float = 20.0):
        start = (self.pose.position.x, self.pose.position.y)
        direction = 1.0 if distance > 0 else -1.0
        msg = Twist()
        if axis == 'y':
            msg.linear.y = direction * speed
        else:
            msg.linear.x = direction * speed
        deadline = time.monotonic() + timeout
        traveled = 0.0
        while rclpy.ok() and traveled < abs(distance):
            if time.monotonic() > deadline:
                self.get_logger().warn('移动超时，提前结束')
                break
            self.pub.publish(msg)
            rclpy.spin_once(self, timeout_sec=0.05)
            traveled = math.hypot(
                self.pose.position.x - start[0], self.pose.position.y - start[1])
        self.stop()
        self.get_logger().info(f'{axis} 方向移动完成: {traveled:.2f} m')

    def save_trajectory(self, path: str):
        with open(path, 'w', newline='') as stream:
            writer = csv.writer(stream)
            writer.writerow(['t', 'x', 'y', 'yaw'])
            for sample in self.samples:
                writer.writerow(sample)
        self.get_logger().info(f'轨迹已保存: {path}')


def main():
    rclpy.init()
    node = MappingDriver()
    try:
        node.move(1.0, axis='x')
        node.move(1.0, axis='y')
        node.move(-1.0, axis='x')
        node.move(-1.0, axis='y')
        node.save_trajectory('/tmp/mapping_trajectory.csv')
        node.get_logger().info('采集完成，按 Ctrl+C 结束 launch 以保存 PCD')
    finally:
        node.stop()
        node.destroy_node()
        rclpy.shutdown()


if __name__ == '__main__':
    main()
