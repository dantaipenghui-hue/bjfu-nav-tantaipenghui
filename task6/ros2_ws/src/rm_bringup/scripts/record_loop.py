#!/usr/bin/env python3
"""录制哨兵闭环决策过程：里程计位姿、激光、全局路径、SLAM 地图、血量与当前行为树节点。"""

import argparse
import json
import math
import time

import rclpy
from nav_msgs.msg import OccupancyGrid, Odometry, Path
from rclpy.node import Node
from rclpy.qos import DurabilityPolicy, QoSProfile, ReliabilityPolicy, qos_profile_sensor_data
from rm_referee_mock.msg import RobotStatus
from sensor_msgs.msg import LaserScan
from std_msgs.msg import String


def yaw_from_quaternion(q):
    return math.atan2(
        2.0 * (q.w * q.z + q.x * q.y),
        1.0 - 2.0 * (q.y * q.y + q.z * q.z))


class LoopRecorder(Node):
    def __init__(self, pose_topic):
        super().__init__('sentry_loop_recorder')
        self.pose = None
        self.scan = None
        self.plan = []
        self.map_msg = None
        self.hp = 200
        self.max_hp = 200
        self.game_started = False
        self.action = '未开赛待命'
        self.frames = []
        self.last_capture = 0.0

        self.create_subscription(Odometry, pose_topic, self.on_odom, 10)
        self.create_subscription(
            LaserScan, '/scan', self.on_scan, qos_profile_sensor_data)
        self.create_subscription(Path, '/plan', self.on_plan, 10)
        self.create_subscription(RobotStatus, '/referee/robot_status', self.on_status, 10)
        self.create_subscription(String, '/decision/active_action', self.on_action, 10)

        map_qos = QoSProfile(
            depth=1,
            durability=DurabilityPolicy.TRANSIENT_LOCAL,
            reliability=ReliabilityPolicy.RELIABLE)
        self.create_subscription(OccupancyGrid, '/map', self.on_map, map_qos)

    def on_odom(self, msg):
        self.pose = msg.pose.pose

    def on_scan(self, msg):
        self.scan = msg

    def on_plan(self, msg):
        self.plan = [[p.pose.position.x, p.pose.position.y] for p in msg.poses]

    def on_status(self, msg):
        self.hp = int(msg.current_hp)
        self.max_hp = int(msg.max_hp)
        self.game_started = msg.game_progress >= 4

    def on_action(self, msg):
        self.action = msg.data

    def on_map(self, msg):
        self.map_msg = msg

    def capture(self):
        if self.pose is None or self.scan is None:
            return
        now = time.monotonic()
        if now - self.last_capture < 0.1:
            return
        self.last_capture = now

        scan = self.scan
        step = 4
        ranges = list(scan.ranges)[::step]
        self.frames.append({
            't': now,
            'x': self.pose.position.x,
            'y': self.pose.position.y,
            'yaw': yaw_from_quaternion(self.pose.orientation),
            'hp': self.hp,
            'max_hp': self.max_hp,
            'game_started': self.game_started,
            'action': self.action,
            'angle_min': scan.angle_min,
            'angle_increment': scan.angle_increment * step,
            'ranges': [float(r) if math.isfinite(r) else -1.0 for r in ranges],
            'plan': self.plan,
        })


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--seconds', type=float, default=60.0)
    parser.add_argument('--output', default='/tmp/sentry_loop.json')
    parser.add_argument('--pose-topic', default='/aft_mapped_to_init')
    args = parser.parse_args()

    rclpy.init()
    node = LoopRecorder(args.pose_topic)
    start = time.monotonic()
    while rclpy.ok() and time.monotonic() - start < args.seconds:
        rclpy.spin_once(node, timeout_sec=0.05)
        node.capture()

    for frame in node.frames:
        frame['t'] -= start

    map_info = None
    if node.map_msg is not None:
        grid = node.map_msg
        map_info = {
            'resolution': grid.info.resolution,
            'origin': [grid.info.origin.position.x, grid.info.origin.position.y],
            'width': grid.info.width,
            'height': grid.info.height,
            'data': list(grid.data),
        }

    with open(args.output, 'w') as stream:
        json.dump({'frames': node.frames, 'map': map_info}, stream)
    print(f'录制 {len(node.frames)} 帧 -> {args.output}')

    node.destroy_node()
    rclpy.shutdown()


if __name__ == '__main__':
    main()
