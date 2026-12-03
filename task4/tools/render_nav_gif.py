#!/usr/bin/env python3
"""把录制的导航数据渲染成俯视避障 GIF。"""

import argparse
import json
import math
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

MAP_YAML = {
    'image': 'RMUL_slam.pgm',
    'resolution': 0.05,
    'origin': (-6.20, -2.33),
}


def load_map(pgm_path: Path):
    image = np.array(Image.open(pgm_path))
    resolution = MAP_YAML['resolution']
    ox, oy = MAP_YAML['origin']
    height, width = image.shape
    extent = [ox, ox + width * resolution, oy, oy + height * resolution]
    return image, extent


def render(pgm_path: Path, record_path: Path, output: Path, fps: int = 5,
           duration: float = 30.0):
    frames = json.loads(record_path.read_text())
    if not frames:
        raise RuntimeError('录制数据为空')

    # 只保留机器人实际运动的片段，再按 duration 做慢放。
    motion_end = frames[0]['t']
    for previous, current in zip(frames, frames[1:]):
        if math.hypot(current['x'] - previous['x'], current['y'] - previous['y']) > 0.001:
            motion_end = current['t']
    frames = [frame for frame in frames if frame['t'] <= motion_end + 0.4]
    source_duration = max(0.1, frames[-1]['t'] - frames[0]['t'])

    image, extent = load_map(pgm_path)
    output.parent.mkdir(parents=True, exist_ok=True)
    temp_dir = output.parent / (output.stem + '_frames')
    temp_dir.mkdir(parents=True, exist_ok=True)

    fig, axis = plt.subplots(figsize=(7.2, 5.8), dpi=100)
    frame_paths = []
    total_frames = max(1, int(duration * fps))
    trail_x, trail_y = [], []
    cursor = 0

    xs = [frame['x'] for frame in frames]
    ys = [frame['y'] for frame in frames]
    x_limits = (min(xs) - 2.0, max(xs) + 2.0)
    y_limits = (min(ys) - 1.8, max(ys) + 1.8)

    for index in range(total_frames):
        target_t = frames[0]['t'] + (index / max(1, total_frames - 1)) * source_duration
        while cursor + 1 < len(frames) and frames[cursor + 1]['t'] <= target_t:
            cursor += 1
        frame = frames[cursor]
        trail_x.append(frame['x'])
        trail_y.append(frame['y'])
        axis.clear()
        axis.imshow(
            image, cmap='gray', vmin=0, vmax=255,
            extent=[extent[0], extent[1], extent[3], extent[2]], origin='upper')
        if frame['plan']:
            plan = np.array(frame['plan'])
            axis.plot(plan[:, 0], plan[:, 1], color='#19c37d', linewidth=2.0,
                      label='全局路径')
        axis.plot(trail_x, trail_y, color='#2f6fdd', linewidth=1.8, alpha=0.9,
                  label='实际轨迹')
        ranges = np.array(frame['ranges'])
        angles = frame['angle_min'] + np.arange(len(ranges)) * frame['angle_increment']
        valid = (ranges > 0.05) & (ranges < 8.0)
        scan_x = frame['x'] + ranges[valid] * np.cos(frame['yaw'] + angles[valid])
        scan_y = frame['y'] + ranges[valid] * np.sin(frame['yaw'] + angles[valid])
        axis.scatter(scan_x, scan_y, s=2.0, c='#00d5ff', alpha=0.75,
                     label='激光障碍点')
        axis.scatter([frame['x']], [frame['y']], s=90, c='#ff3b30', marker='o',
                     edgecolors='white', linewidths=0.6, label='哨兵')
        axis.arrow(
            frame['x'], frame['y'], 0.45 * math.cos(frame['yaw']),
            0.45 * math.sin(frame['yaw']), head_width=0.18, head_length=0.22,
            fc='#ff3b30', ec='white', linewidth=0.4, zorder=5)
        axis.set_xlim(x_limits)
        axis.set_ylim(y_limits)
        axis.set_aspect('equal')
        axis.set_title(f'Nav2 自主导航与避障（慢放）  t={index / fps:.1f}s', fontsize=12)
        axis.set_xlabel('x / m')
        axis.set_ylabel('y / m')
        axis.grid(True, color='white', alpha=0.15, linewidth=0.5)
        axis.legend(loc='lower right', fontsize=8, framealpha=0.8)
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
        gif_frames.append(img.convert('P', palette=Image.ADAPTIVE, colors=48))
    gif_frames[0].save(
        output, save_all=True, append_images=gif_frames[1:],
        duration=int(1000 / fps), loop=0, optimize=True, disposal=2)
    print(f'已输出 {output}，{len(gif_frames)} 帧，约 {output.stat().st_size/1024/1024:.1f} MB')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--map', default='task4/maps/RMUL_slam.pgm')
    parser.add_argument('--record', default='/tmp/nav_record.json')
    parser.add_argument('--output', default='task4/screenshots/nav_avoidance.gif')
    parser.add_argument('--fps', type=int, default=4)
    parser.add_argument('--duration', type=float, default=30.0)
    args = parser.parse_args()
    render(Path(args.map), Path(args.record), Path(args.output), args.fps, args.duration)


if __name__ == '__main__':
    main()
