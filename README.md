# bjfu-nav-tantaipenghui

BJFU 森林狼战队算法组 · 零基础培训个人练习仓库（Git / GitHub + C++ 基础）。

## 仓库结构

```text
.
├── README.md               # 本文件：仓库说明与验收指引
├── .gitignore              # C++ 构建产物与编辑器配置忽略规则
├── task1/                  # 任务一：Ubuntu 22.04 环境部署与 Git 基础操作
│   ├── README.md           # 部署方法、环境验证与整改对照
│   ├── commands.md         # 终端常用命令练习笔记
│   └── screenshots/        # 环境验证截图
├── task2/                  # 任务二：C++ 基础练习 + VS Code 断点单步调试
│   ├── README.md           # 工程说明、调试步骤与截图讲解
│   ├── CMakeLists.txt      # CMake 构建脚本
│   ├── include/            # 头文件
│   ├── src/                # hello_world / score_stats / swap 源码
│   ├── scores.txt          # score_stats 输入数据
│   └── screenshots/debug/  # 01~15 断点单步调试截图（按顺序）
├── task3/                  # 任务三：Hello OOP & ROS 2
│   ├── README.md           # 设计说明、运行步骤、验证记录
│   ├── ros2_ws/src/rm_oop_demo  # ROS 2 功能包（节点 / msg / srv / launch / rviz）
│   └── screenshots/        # rqt_graph、TF 树、RViz2 截图与录屏
├── task4/                  # 任务四：Hello SLAM & Planning
│   ├── README.md           # SLAM / A* / Nav2 实现、调参与验收记录
│   ├── a_star_planner/     # 手写 C++ 栅格 A* ROS 2 功能包
│   ├── config/             # Point-LIO 保存配置、Nav2 调参文件
│   ├── launch/             # 无界面仿真 + SLAM、Nav2 演示 launch
│   ├── maps/               # PCD 点云图、PGM/YAML 栅格地图
│   ├── tools/              # pcd2pgm、位姿桥接、录制与 GIF 渲染
│   └── screenshots/        # A* 对比、SLAM 地图、AMCL 收敛、避障 GIF
└── task5/                  # 任务五：Hello Decision
    ├── README.md           # 行为树设计、节点说明与验收记录
    ├── config/             # sentry_decision.xml（含 TreeNodesModel）
    ├── include/ src/       # 自定义节点与主程序
    ├── screenshots/        # Groot2 决策树截图
    └── logs/               # 手动场景与自动模拟运行日志
```

## 任务索引

| 任务 | 内容 | 文档 |
| ---- | ---- | ---- |
| task1 | Ubuntu 22.04 环境部署与 Git 基础操作 | [task1/README.md](./task1/README.md) |
| task2 | C++ 基础练习（hello_world / score_stats / swap）+ VS Code 断点单步调试 | [task2/README.md](./task2/README.md) |
| task3 | ROS 2 面向对象节点：底盘里程计 + 裁判模拟 + 键盘遥控 + TF2 | [task3/README.md](./task3/README.md) |
| task4 | Hello SLAM & Planning：Point-LIO 建图 + AMCL 重定位 + 手写 A* + Nav2 避障 | [task4/README.md](./task4/README.md) |
| task5 | Hello Decision：BehaviorTree.CPP 行为树 + Groot2 编排哨兵战术决策 | [task5/README.md](./task5/README.md) |

## 快速验收 task2

干净终端中 clone 后按下面步骤即可一次编译通过：

```bash
git clone git@github.com:dantaipenghui-hue/bjfu-nav-tantaipenghui.git
cd bjfu-nav-tantaipenghui/task2

cmake -S . -B build
cmake --build build

./build/hello_world            # Hello World
./build/score_stats scores.txt # 最大值 96 / 最小值 78 / 平均值 87.80 / 从高到低 96 92 88 85 78
./build/swap                   # 传值不交换，传指针/传引用交换成功
```

断点与单步调试截图（01~15，按顺序编号）见
[task2/screenshots/debug](./task2/screenshots/debug/)，逐张说明见
[task2/README.md](./task2/README.md#五vs-code-断点单步调试截图按顺序)。

## 快速验收 task3

```bash
source /opt/ros/humble/setup.bash
cd bjfu-nav-tantaipenghui/task3/ros2_ws
colcon build --symlink-install        # 0 警告
source install/setup.bash

ros2 launch rm_oop_demo bringup.launch.py   # 两节点 + 键盘遥控 + RViz2
ros2 service call /supplyhp rm_oop_demo/srv/SupplyHp "{amount: 50}"
```

> 含自定义 msg/srv 的工作空间需放在纯英文路径下，否则 rosidl 生成阶段会失败。
> rqt_graph、TF 树、RViz2 截图与录屏见 [task3/screenshots](./task3/screenshots/)，
> 设计与验证记录见 [task3/README.md](./task3/README.md)。

## 快速验收 task4

```bash
source /opt/ros/humble/setup.bash
source ~/projects/pb_rm_simulation/install/setup.bash   # 外部 RM 仿真依赖

cd bjfu-nav-tantaipenghui/task4
colcon build --packages-select a_star_planner
source install/setup.bash

# A*：同一地图、同一起终点，对比三种启发函数
./install/a_star_planner/lib/a_star_planner/a_star_demo \
  a_star_planner/maps/RMUL.pgm 29 175 242 41 /tmp/astar

ros2 launch a_star_planner a_star_demo.launch.py rviz:=true

# SLAM：无界面 Gazebo + Point-LIO（Ctrl+C 保存 PCD）
ros2 launch launch/slam_mapping.launch.py

# Nav2：动态障碍场景 + AMCL + TEB
ros2 launch launch/nav_demo.launch.py rviz:=true
python3 tools/nav_route.py
```

结果、参数与踩坑记录见 [task4/README.md](./task4/README.md)；PCD/PGM 地图见
[task4/maps](./task4/maps/)，A* 对比、AMCL 收敛与 30 s 避障 GIF 见
[task4/screenshots](./task4/screenshots/)。

## 快速验收 task5

```bash
cd bjfu-nav-tantaipenghui/task5
cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/.local   # BehaviorTree.CPP 4.6.2 装在 ~/.local
cmake --build build -j4

./build/sentry_bt --tree config/sentry_decision.xml
# 依次输入 start → hit 150 → ammo 40 → end，观察分支实时切换
```

决策树可用 `groot2 --file config/sentry_decision.xml` 打开；结构与节点说明见
[task5/README.md](./task5/README.md)，Groot2 截图见 [task5/screenshots](./task5/screenshots/)，
手动场景与自动模拟日志见 [task5/logs](./task5/logs/)。

## 分支说明

`dev` 分支上的修改已合并回 `main`，当前 `main` 为唯一有效分支，仓库内容以 `main` 为准。
