#!/usr/bin/env python3
"""录制 Nav2 导航过程（AMCL 位姿、激光、全局路径），供渲染 GIF。"""

import argparse
import json
import math
import time

import rclpy
from geometry_msgs.msg import PoseWithCovarianceStamped
from nav_msgs.msg import Path
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from sensor_msgs.msg import LaserScan


def yaw_from_quaternion(q):
    return math.atan2(
        2.0 * (q.w * q.z + q.x * q.y),
        1.0 - 2.0 * (q.y * q.y + q.z * q.z))


class NavRecorder(Node):
    def __init__(self):
        super().__init__('nav_recorder')
        self.pose = None
        self.scan = None
        self.plan = []
        self.frames = []
        self.last_capture = 0.0
        self.create_subscription(
            PoseWithCovarianceStamped, '/amcl_pose', self.on_pose, 10)
        self.create_subscription(LaserScan, '/scan', self.on_scan, qos_profile_sensor_data)
        self.create_subscription(Path, '/plan', self.on_plan, 10)

    def on_pose(self, msg):
        self.pose = msg.pose.pose

    def on_scan(self, msg):
        self.scan = msg

    def on_plan(self, msg):
        self.plan = [[p.pose.position.x, p.pose.position.y] for p in msg.poses]

    def capture(self):
        if self.pose is None or self.scan is None:
            return
        now = time.monotonic()
        if now - self.last_capture < 0.1:
            return
        self.last_capture = now
        scan = self.scan
        step = 3
        ranges = list(scan.ranges)[::step]
        self.frames.append({
            't': now,
            'x': self.pose.position.x,
            'y': self.pose.position.y,
            'yaw': yaw_from_quaternion(self.pose.orientation),
            'angle_min': scan.angle_min,
            'angle_increment': scan.angle_increment * step,
            'ranges': [float(r) if math.isfinite(r) else -1.0 for r in ranges],
            'plan': self.plan,
        })


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--seconds', type=float, default=35.0)
    parser.add_argument('--output', default='/tmp/nav_record.json')
    args = parser.parse_args()

    rclpy.init()
    node = NavRecorder()
    start = time.monotonic()
    while rclpy.ok() and time.monotonic() - start < args.seconds:
        rclpy.spin_once(node, timeout_sec=0.05)
        node.capture()

    for frame in node.frames:
        frame['t'] -= start
    with open(args.output, 'w') as stream:
        json.dump(node.frames, stream)
    print(f'录制 {len(node.frames)} 帧 -> {args.output}')
    node.destroy_node()
    rclpy.shutdown()


if __name__ == '__main__':
    main()
