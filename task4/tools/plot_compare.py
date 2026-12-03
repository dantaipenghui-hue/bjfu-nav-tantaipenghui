import csv
import sys
from pathlib import Path

import numpy as np
from PIL import Image

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

plt.rcParams["font.sans-serif"] = [
    "Noto Sans CJK SC",
    "Noto Sans CJK JP",
    "Noto Sans CJK HK",
    "DejaVu Sans",
]
plt.rcParams["axes.unicode_minus"] = False

TITLES = {
    "dijkstra": "Dijkstra（h = 0）",
    "manhattan": "曼哈顿距离",
    "euclidean": "欧氏距离",
}
COLORS = {
    "dijkstra": "#e8463a",
    "manhattan": "#1dc981",
    "euclidean": "#2f6fdd",
}


def read_path(csv_path: Path):
    xs, ys = [], []
    with csv_path.open() as stream:
        reader = csv.DictReader(stream)
        for row in reader:
            xs.append(int(row["x"]))
            ys.append(int(row["y"]))
    return xs, ys


def read_stats(csv_path: Path):
    stats = {}
    with csv_path.open() as stream:
        reader = csv.DictReader(stream)
        for row in reader:
            stats[row["heuristic"]] = row
    return stats


def main():
    if len(sys.argv) < 8:
        print(
            "用法: plot_compare.py <map.pgm> <start_x> <start_y> <goal_x> "
            "<goal_y> <数据目录> <输出PNG>"
        )
        return 1

    map_path = Path(sys.argv[1])
    start = (int(sys.argv[2]), int(sys.argv[3]))
    goal = (int(sys.argv[4]), int(sys.argv[5]))
    data_dir = Path(sys.argv[6])
    output_png = Path(sys.argv[7])

    image = np.array(Image.open(map_path))
    stats = read_stats(data_dir / "stats.csv")

    fig, axes = plt.subplots(1, 3, figsize=(13.5, 5.0), constrained_layout=True)
    for axis, name in zip(axes, ["dijkstra", "manhattan", "euclidean"]):
        axis.imshow(image, cmap="gray", vmin=0, vmax=255)
        xs, ys = read_path(data_dir / f"path_{name}.csv")
        axis.plot(xs, ys, color=COLORS[name], linewidth=2.2, label="规划路径")
        axis.scatter([start[0]], [start[1]], c="#1f77b4", s=55, marker="o", label="起点")
        axis.scatter([goal[0]], [goal[1]], c="#ffb000", s=70, marker="*", label="终点")
        axis.set_title(TITLES[name], fontsize=13)
        row = stats[name]
        axis.set_xlabel(
            f"扩展节点 {row['expanded_nodes']} | 路径代价 {float(row['path_cost_m']):.2f} m "
            f"| {float(row['elapsed_ms']):.2f} ms",
            fontsize=10,
        )
        axis.set_xticks([])
        axis.set_yticks([])
        for spine in axis.spines.values():
            spine.set_visible(False)

    axes[0].legend(loc="lower right", fontsize=9, framealpha=0.85)
    fig.suptitle("A* 启发函数对比（RMUL 栅格地图）", fontsize=15)
    output_png.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(output_png, dpi=200, bbox_inches="tight")
    print(f"saved {output_png}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
