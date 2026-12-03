#!/usr/bin/env python3
"""按窗口标题抓取 X11/XWayland 窗口，输出 PNG 截图或 GIF 录屏。

用法:
  capture_gif.py still  --name RViz2 --output out.png
  capture_gif.py record --name RViz2 --output out.gif --seconds 30 --fps 3
"""

import argparse
import struct
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image


def find_window(name: str) -> str:
    result = subprocess.run(
        ["xdotool", "search", "--name", name],
        capture_output=True, text=True, check=False)
    window_ids = [line.strip() for line in result.stdout.splitlines() if line.strip()]
    if not window_ids:
        raise RuntimeError(f"未找到标题包含 {name!r} 的窗口")

    # RViz 会创建 Qt Selection Owner（3x3）等辅助窗口，选择面积最大的主窗口。
    best_id = window_ids[0]
    best_area = 0
    for window_id in window_ids:
        geometry = subprocess.run(
            ["xdotool", "getwindowgeometry", "--shell", window_id],
            capture_output=True, text=True, check=False)
        values = {}
        for line in geometry.stdout.splitlines():
            if "=" in line:
                key, value = line.split("=", 1)
                values[key] = value
        try:
            area = int(values.get("WIDTH", 0)) * int(values.get("HEIGHT", 0))
        except ValueError:
            area = 0
        if area > best_area:
            best_area = area
            best_id = window_id
    return best_id


def capture_xwd(window_id: str) -> Image.Image:
    result = subprocess.run(
        ["xwd", "-id", window_id, "-silent"],
        capture_output=True, check=False)
    if result.returncode != 0 or len(result.stdout) < 100:
        raise RuntimeError("xwd 抓取失败: " + result.stderr.decode("utf-8", "ignore"))
    data = result.stdout

    header = struct.unpack(">25I", data[:100])
    header_size = header[0]
    width, height = header[4], header[5]
    bits_per_pixel = header[11]
    bytes_per_line = header[12]
    ncolors = header[19]

    pixel_offset = header_size + ncolors * 12
    pixels = data[pixel_offset:]
    if len(pixels) < bytes_per_line * height:
        raise RuntimeError(
            f"XWD 像素数据不完整: {len(pixels)} < {bytes_per_line * height}")

    if bits_per_pixel == 32:
        return Image.frombytes("RGB", (width, height), pixels, "raw", "BGRX")
    if bits_per_pixel == 24:
        if bytes_per_line == width * 4:
            return Image.frombytes("RGB", (width, height), pixels, "raw", "BGRX")
        return Image.frombytes("RGB", (width, height), pixels, "raw", "BGR")
    if bits_per_pixel == 16:
        return Image.frombytes("RGB", (width, height), pixels, "raw", "BGR;16")
    raise RuntimeError(f"暂不支持 {bits_per_pixel} bpp 的 XWD 图像")


def save_still(args) -> int:
    window_id = find_window(args.name)
    image = capture_xwd(window_id)
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    image.save(output)
    print(f"已保存截图 {output} ({image.width}x{image.height})")
    return 0


def save_record(args) -> int:
    window_id = find_window(args.name)
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)

    frame_dir = output.parent / (output.stem + "_frames")
    frame_dir.mkdir(parents=True, exist_ok=True)

    fps = max(1, args.fps)
    total = max(1, int(args.seconds * fps))
    interval = 1.0 / fps
    frames = []

    start = time.monotonic()
    for index in range(total):
        target = start + index * interval
        delay = target - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        try:
            image = capture_xwd(window_id)
        except RuntimeError as error:
            print(f"第 {index} 帧抓取失败: {error}", file=sys.stderr)
            continue
        if args.width > 0 and image.width > args.width:
            ratio = args.width / image.width
            image = image.resize(
                (args.width, max(1, int(image.height * ratio))), Image.LANCZOS)
        image = image.convert("P", palette=Image.ADAPTIVE, colors=128)
        frames.append(image)
        if args.keep_frames:
            image.save(frame_dir / f"frame_{index:04d}.png")

    if not frames:
        print("没有抓到任何帧", file=sys.stderr)
        return 1

    frames[0].save(
        output,
        save_all=True,
        append_images=frames[1:],
        duration=int(1000 / fps),
        loop=0,
        optimize=True,
        disposal=2)
    print(
        f"已保存 GIF {output}: {len(frames)} 帧, {args.seconds}s @ {fps}fps, "
        f"约 {output.stat().st_size / 1024 / 1024:.1f} MB")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)

    still = subparsers.add_parser("still", help="抓取单张 PNG")
    still.add_argument("--name", default="RViz", help="窗口标题关键字")
    still.add_argument("--output", required=True)
    still.set_defaults(func=save_still)

    record = subparsers.add_parser("record", help="录制 GIF")
    record.add_argument("--name", default="RViz", help="窗口标题关键字")
    record.add_argument("--output", required=True)
    record.add_argument("--seconds", type=float, default=30.0)
    record.add_argument("--fps", type=int, default=3)
    record.add_argument("--width", type=int, default=720)
    record.add_argument("--keep-frames", action="store_true")
    record.set_defaults(func=save_record)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
