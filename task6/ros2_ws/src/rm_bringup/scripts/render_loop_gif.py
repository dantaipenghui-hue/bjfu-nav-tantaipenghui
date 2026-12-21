#!/usr/bin/env python3
"""把录制的闭环数据渲染成俯视图 GIF：SLAM 地图 + 轨迹 + 目标点 + 血量 + 当前行为树节点。"""

import argparse
import json
import math
import tempfile
from pathlib import Path

import matplotlib

matplotlib.use('Agg')
import matplotlib.font_manager as font_manager  # noqa: E402
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

font_manager.fontManager.addfont(
    '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc')
plt.rcParams['font.sans-serif'] = [
    'Noto Sans CJK JP', 'Noto Sans CJK SC', 'DejaVu Sans']
plt.rcParams['axes.unicode_minus'] = False

CENTER = (3.0, 0.0)
SUPPLY = (0.5, 0.0)


def build_background(map_info):
    """把 SLAM 的 OccupancyGrid 转成灰度图；没有地图时返回 None。"""
    if not map_info:
        return None, None
    width = map_info['width']
    height = map_info['height']
    data = np.array(map_info['data'], dtype=np.int16).reshape(height, width)

    image = np.full((height, width), 205, dtype=np.uint8)  # unknown -> 灰
    image[data == 0] = 254                                # free -> 白
    image[data >= 50] = 0                                 # occupied -> 黑

    resolution = map_info['resolution']
    ox, oy = map_info['origin']
    extent = [ox, ox + width * resolution, oy, oy + height * resolution]
    return image, extent


def render(record_path: Path, output: Path, fps: int = 4, duration: float = 40.0):
    payload = json.loads(record_path.read_text())
    frames = payload['frames']
    if not frames:
        raise RuntimeError('录制数据为空')

    motion_end = frames[0]['t']
    for previous, current in zip(frames, frames[1:]):
        if math.hypot(current['x'] - previous['x'], current['y'] - previous['y']) > 0.001:
            motion_end = current['t']
    frames = [frame for frame in frames if frame['t'] <= motion_end + 0.5]
    source_duration = max(0.1, frames[-1]['t'] - frames[0]['t'])

    image, extent = build_background(payload.get('map'))
    output.parent.mkdir(parents=True, exist_ok=True)
    # 中间帧放系统临时目录，避免污染仓库
    temp_dir = Path(tempfile.mkdtemp(prefix='sentry_gif_'))

    fig, axis = plt.subplots(figsize=(7.4, 5.6), dpi=100)
    frame_paths = []
    total_frames = max(1, int(duration * fps))
    trail_x, trail_y = [], []
    cursor = 0

    xs = [frame['x'] for frame in frames]
    ys = [frame['y'] for frame in frames]
    x_limits = (min(min(xs), SUPPLY[0]) - 1.2, max(max(xs), CENTER[0]) + 1.2)
    y_limits = (min(ys) - 1.4, max(ys) + 1.6)

    for index in range(total_frames):
        target_t = frames[0]['t'] + (index / max(1, total_frames - 1)) * source_duration
        while cursor + 1 < len(frames) and frames[cursor + 1]['t'] <= target_t:
            cursor += 1
        frame = frames[cursor]
        trail_x.append(frame['x'])
        trail_y.append(frame['y'])

        axis.clear()
        if image is not None:
            axis.imshow(
                image, cmap='gray', vmin=0, vmax=255, alpha=0.9,
                extent=[extent[0], extent[1], extent[3], extent[2]], origin='upper')

        axis.scatter([CENTER[0]], [CENTER[1]], s=140, marker='*', c='#ffb300',
                     edgecolors='black', linewidths=0.6, zorder=6,
                     label='中心点（出击目标）')
        axis.scatter([SUPPLY[0]], [SUPPLY[1]], s=100, marker='s', c='#19c37d',
                     edgecolors='black', linewidths=0.6, zorder=6, label='补给区')

        if frame['plan']:
            plan = np.array(frame['plan'])
            axis.plot(plan[:, 0], plan[:, 1], color='#19c37d', linewidth=2.0,
                      label='Nav2 全局路径')
        axis.plot(trail_x, trail_y, color='#2f6fdd', linewidth=1.8, alpha=0.9,
                  label='实际轨迹')

        ranges = np.array(frame['ranges'])
        angles = frame['angle_min'] + np.arange(len(ranges)) * frame['angle_increment']
        valid = (ranges > 0.05) & (ranges < 6.0)
        scan_x = frame['x'] + ranges[valid] * np.cos(frame['yaw'] + angles[valid])
        scan_y = frame['y'] + ranges[valid] * np.sin(frame['yaw'] + angles[valid])
        axis.scatter(scan_x, scan_y, s=2.5, c='#00b8d9', alpha=0.65, label='激光障碍点')

        axis.scatter([frame['x']], [frame['y']], s=90, c='#ff3b30', marker='o',
                     edgecolors='white', linewidths=0.6, zorder=7, label='哨兵')
        axis.arrow(
            frame['x'], frame['y'], 0.45 * math.cos(frame['yaw']),
            0.45 * math.sin(frame['yaw']), head_width=0.18, head_length=0.22,
            fc='#ff3b30', ec='white', linewidth=0.4, zorder=7)

        hp_ratio = frame['hp'] / max(1, frame['max_hp'])
        hp_color = '#ff3b30' if hp_ratio < 0.3 else '#ff9f0a' if hp_ratio < 0.6 else '#19c37d'
        axis.text(
            0.02, 0.97,
            f"HP {frame['hp']}/{frame['max_hp']}\n当前节点：{frame['action']}",
            transform=axis.transAxes, va='top', ha='left', fontsize=10,
            bbox={'boxstyle': 'round,pad=0.4', 'facecolor': 'white', 'alpha': 0.88,
                  'edgecolor': hp_color, 'linewidth': 2.0})

        run_seconds = target_t - frames[0]['t']
        axis.set_title(
            f'哨兵自主巡航决策：出击中心点 → 低血打断回防 → 补给回血 → 再出击   t={run_seconds:.1f}s',
            fontsize=10.5)
        axis.set_xlim(x_limits)
        axis.set_ylim(y_limits)
        axis.set_aspect('equal')
        axis.set_xlabel('x / m')
        axis.set_ylabel('y / m')
        axis.grid(True, color='white', alpha=0.15, linewidth=0.5)
        axis.legend(loc='lower right', fontsize=8, framealpha=0.85)
        fig.tight_layout()

        frame_path = temp_dir / f'frame_{index:04d}.png'
        fig.savefig(frame_path)
        frame_paths.append(frame_path)

    plt.close(fig)
    gif_frames = []
    for path in frame_paths:
        img = Image.open(path).convert('RGB')
        if img.width > 640:
            ratio = 640 / img.width
            img = img.resize((640, int(img.height * ratio)), Image.LANCZOS)
        gif_frames.append(img.convert('P', palette=Image.ADAPTIVE, colors=64))
    gif_frames[0].save(
        output, save_all=True, append_images=gif_frames[1:],
        duration=int(1000 / fps), loop=0, optimize=True, disposal=2)
    print(f'已输出 {output}，{len(gif_frames)} 帧，约 {output.stat().st_size / 1024 / 1024:.1f} MB')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--record', default='/tmp/sentry_loop.json')
    parser.add_argument('--output', default='screenshots/sentry_loop.gif')
    parser.add_argument('--fps', type=int, default=4)
    parser.add_argument('--duration', type=float, default=40.0)
    args = parser.parse_args()
    render(Path(args.record), Path(args.output), args.fps, args.duration)


if __name__ == '__main__':
    main()
