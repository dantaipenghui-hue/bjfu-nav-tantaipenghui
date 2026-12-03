#!/usr/bin/env python3
"""依次发送 Nav2 目标点，用于演示与录制避障过程。"""

import time

import rclpy
from geometry_msgs.msg import PoseStamped
from nav2_msgs.action import NavigateToPose
from rclpy.action import ActionClient
from rclpy.node import Node


GOALS = [
    (2.5, 0.8),
    (2.5, -0.5),
    (0.8, -0.5),
    (0.8, 0.8),
    (2.2, 0.0),
]


class RouteDriver(Node):
    def __init__(self):
        super().__init__('nav_route_driver')
        self.client = ActionClient(self, NavigateToPose, '/navigate_to_pose')
        self.client.wait_for_server(timeout_sec=20.0)
        self.get_logger().info('导航动作服务器已连接')

    def go(self, x: float, y: float, timeout: float = 45.0):
        goal = NavigateToPose.Goal()
        goal.pose = PoseStamped()
        goal.pose.header.frame_id = 'map'
        goal.pose.header.stamp = self.get_clock().now().to_msg()
        goal.pose.pose.position.x = x
        goal.pose.pose.position.y = y
        goal.pose.pose.orientation.w = 1.0

        send_future = self.client.send_goal_async(goal)
        rclpy.spin_until_future_complete(self, send_future, timeout_sec=5.0)
        handle = send_future.result()
        if handle is None or not handle.accepted:
            self.get_logger().warn(f'目标 ({x:.1f}, {y:.1f}) 被拒绝')
            return False

        result_future = handle.get_result_async()
        deadline = time.monotonic() + timeout
        while rclpy.ok() and not result_future.done():
            if time.monotonic() > deadline:
                self.get_logger().warn(f'目标 ({x:.1f}, {y:.1f}) 超时')
                handle.cancel_goal_async()
                return False
            rclpy.spin_once(self, timeout_sec=0.1)

        status = result_future.result().status if result_future.done() else None
        self.get_logger().info(f'目标 ({x:.1f}, {y:.1f}) 完成，status={status}')
        return status == 4  # SUCCEEDED


def main():
    rclpy.init()
    node = RouteDriver()
    try:
        for x, y in GOALS:
            node.go(x, y)
    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == '__main__':
    main()
