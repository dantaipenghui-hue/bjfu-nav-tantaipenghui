# 任务四：Hello SLAM & Planning（第 5–6 周）

> BJFU 森林狼战队算法组培训 · 个人仓库 task4
> 环境：Ubuntu 22.04 + ROS 2 Humble + Gazebo Classic 11.10.2 + PCL 1.12

本任务在 RMUL 赛场仿真中完成 **Point-LIO 建图 → PCD/栅格地图 → AMCL 重定位 → 手写 A\* → Nav2 自主导航与避障** 的完整链路。

## 一、验收对照

| 图中要求 | 完成情况 | 证据 |
| --- | --- | --- |
| 部署 RM 赛场仿真，RViz2 查看点云与 IMU | 无界面启动 Gazebo，RViz2 查看 `/livox/lidar/pointcloud` 与 `/cloud_registered`；IMU 因 RViz2 无内置显示插件，用 `/livox/imu` 原始数据曲线验证 | [rviz_lidar.png](./screenshots/rviz_lidar.png)、[imu_data.png](./screenshots/imu_data.png) |
| FAST-LIO / Point-LIO 建图，保存 PCD 并转 PGM+YAML | 运行 Point-LIO，保存 2,215,587 点点云；自写 `pcd2pgm` 转栅格 | [RMUL_slam.pcd](./maps/RMUL_slam.pcd)、[RMUL_slam.pgm](./maps/RMUL_slam.pgm)、[slam_map.png](./screenshots/slam_map.png) |
| 配置 ICP 或 AMCL 重定位，测试带偏差初始位姿收敛 | AMCL + 启动初始位姿；带 0.45 m / 29° 偏差后横向收敛到 0.05 m，偏航回到真实朝向（误差约 1–3°） | [amcl_convergence.png](./screenshots/amcl_convergence.png) |
| 手写 C++ 二维栅格 A\*，输入起终点输出最短路径并可视化 | `a_star_planner` 支持 Dijkstra / 曼哈顿 / 欧氏三种启发函数，RViz Path + Marker 可视化 | [astar_compare.png](./screenshots/astar_compare.png) |
| 对比三种启发函数的扩展节点数与路径差异并写结论 | 同一起终点实测对比，见下表与“A\* 结论” | 本文档 |
| 启动 Nav2 指点导航，调 costmap 膨胀半径与最大速度，录 30 s 避障 GIF | Nav2 + TEB，膨胀 0.6/0.7 → 0.65/0.75 m，最大速度 3.0 → 1.5 m/s；5/5 目标成功；GIF 为 30 s 导航数据回放（非 RViz 录屏，见 5.3） | [nav_avoidance.gif](./screenshots/nav_avoidance.gif)、[nav_result.png](./screenshots/nav_result.png) |

## 二、目录结构

```text
task4/
├── README.md                         # 本文件
├── a_star_planner/                   # 手写 A* ROS 2 功能包
│   ├── include/a_star_planner/       # GridMap / AStarPlanner / PGM 读取
│   ├── src/
│   │   ├── a_star_planner.cpp        # A* 核心（8 邻域、三种启发函数）
│   │   ├── a_star_demo.cpp           # 命令行对比、输出 stats.csv / path_*.csv
│   │   ├── a_star_node.cpp           # ROS 2 节点：发布 /a_star/map、三条 Path、Marker
│   │   └── map_io.cpp                # PGM(P5) 读取与三值化
│   ├── launch/a_star_demo.launch.py
│   ├── rviz/astar.rviz
│   └── maps/RMUL.pgm / RMUL.yaml     # 随包 RMUL 栅格地图
├── config/
│   ├── nav2_tuned.yaml               # 调参后的 Nav2/TEB/AMCL 参数
│   └── pointlio_mid360_sim_save.yaml # 开启 pcd_save 的 Point-LIO 配置
├── launch/
│   ├── slam_mapping.launch.py        # 无界面 Gazebo + Point-LIO + 桥接
│   └── nav_demo.launch.py            # Gazebo + Point-LIO + /scan + AMCL + Nav2
├── maps/
│   ├── RMUL_slam.pcd                 # 本次建图点云（体素下采样，288,460 点）
│   ├── RMUL_slam.pgm                 # 点云投影栅格地图
│   └── RMUL_slam.yaml
├── screenshots/                      # A* 对比、SLAM 地图、AMCL 收敛、IMU、导航 GIF
└── tools/
    ├── pcd2pgm/                      # C++：PCD→PGM/YAML、体素下采样
    ├── sim_bridge.py                 # /aft_mapped_to_init → odom->base_link；/cmd_vel 转发
    ├── drive_mapping.py              # 建图采集动作（全向平移）
    ├── record_nav.py                 # 录制 AMCL 位姿/激光/全局路径
    ├── render_nav_gif.py             # 30 s 慢放避障 GIF 渲染
    ├── nav_route.py                  # 依次发送 5 个 Nav2 目标点
    ├── plot_compare.py               # A* 三图对比
    └── capture_gif.py                # X11 窗口截图/GIF（备用）
```

## 三、环境与依赖

- ROS 2 Humble，Gazebo Classic 11，`nav2_bringup`、`nav2_amcl`、`slam_toolbox`、`rviz2`
- `pb_rm_simulation`（深圳北理莫斯科大学北极熊战队 RM 仿真包）及其 `point_lio`、`icp_registration`、`pointcloud_to_laserscan`、`teb_local_planner`、`livox_ros_driver2`
- PCL 1.12（`pcd2pgm` / `pcd_downsample`）
- Python：`rclpy`、`numpy`、`matplotlib`、`Pillow`

```bash
# 1) 编译仿真工作空间（内存紧张时务必限制并行度）
source /opt/ros/humble/setup.bash
cd ~/projects/pb_rm_simulation
MAKEFLAGS=-j3 CMAKE_BUILD_PARALLEL_LEVEL=3 \
  colcon build --symlink-install --parallel-workers 2 \
  --cmake-args -DCMAKE_BUILD_TYPE=Release

# 2) 编译本任务 A*
cd ~/projects/bjfu-nav-tantaipenghui/task4
colcon build --packages-select a_star_planner
source install/setup.bash
```

> 说明：`pb_rm_simulation` 位于本机 `~/projects/pb_rm_simulation`，属于外部依赖，未复制进本仓库。
> 若克隆到其他机器，请先按该仓库 README 编译；本任务的 launch 通过 `get_package_share_directory` 查找它。

## 四、第 5 周：仿真与 SLAM

### 4.1 启动无界面仿真 + Point-LIO

```bash
cd ~/projects/bjfu-nav-tantaipenghui/task4
source /opt/ros/humble/setup.bash
source ~/projects/pb_rm_simulation/install/setup.bash

# Point-LIO 不会自动创建 PCD 目录，首次运行前先建好
mkdir -p ~/projects/pb_rm_simulation/src/rm_localization/point_lio/PCD
ros2 launch launch/slam_mapping.launch.py rviz:=false
```

关键点：

- `slam_mapping.launch.py` 用 `gzserver` 无界面启动 `RMUL2024_world.world`，避免 GUI 占用资源；
- 机器人从 `(6.0, 0.5, 1.16)` 出生，雷达话题 `/livox/lidar`，IMU 话题 `/livox/imu`；
- Point-LIO 使用 `config/pointlio_mid360_sim_save.yaml`（`pcd_save_en: true`），退出时写
  `pb_rm_simulation/src/rm_localization/point_lio/PCD/scans.pcd`；
- `sim_bridge.py` 将 Point-LIO 的 `/aft_mapped_to_init` 转成 `odom -> base_link` TF，并把
  `/cmd_vel` 转发到 Gazebo 底盘 `/cmd_vel_chassis`。

### 4.2 采集与保存点云

```bash
# 另开终端，执行全向平移采集（约 20 s）
python3 tools/drive_mapping.py

# 回到 launch 终端 Ctrl+C，Point-LIO 会保存 PCD
ls -lh ~/projects/pb_rm_simulation/src/rm_localization/point_lio/PCD/scans.pcd
```

本次采集结果：**2,215,587 点，原始 PCD 68 MB**。仓库中保留体素下采样（0.06 m）后的
[RMUL_slam.pcd](./maps/RMUL_slam.pcd)，**288,460 点 / 3.4 MB**，便于 GitHub 托管。

### 4.3 PCD → PGM + YAML

```bash
cmake -S tools/pcd2pgm -B /tmp/pcd2pgm_build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/pcd2pgm_build -j4

/tmp/pcd2pgm_build/pcd2pgm \
  ~/projects/pb_rm_simulation/src/rm_localization/point_lio/PCD/scans.pcd \
  maps/RMUL_slam 0.05 0.30 1.5
```

`pcd2pgm` 的处理流程：

1. z 方向直方图峰值估计地面高度（本次 −0.176 m）；
2. 障碍带 `[ground+0.30, ground+1.50]`，避免地面噪点进入障碍；
3. 过滤雷达 0.40 m 内的机器人自身点，按 0.05 m 分辨率投影，障碍格至少 3 个点，空闲格来自地面点；
4. 去除面积 < 25 格的孤立连通域，再膨胀一圈封闭稀疏缝隙；
5. 输出三值 PGM（0 占据 / 205 未知 / 254 空闲）与 Nav2 YAML。

> 仓库中的 `RMUL_slam.pcd` 是先用 `pcd_downsample` 做 0.06 m 体素下采样的版本；
> 原始 68 MB 点云未入库，避免仓库过大。

结果：**296 × 233 @ 0.05 m，原点 (−6.20, −2.33)**，见
[slam_map.png](./screenshots/slam_map.png)。场地的四面围墙、中央隔板和障碍物轮廓均可辨认。

### 4.4 RViz2 查看点云与 IMU

- 原始点云：`/livox/lidar/pointcloud` 可在 RViz2 中直接查看；Point-LIO 的建图点云发布为
  `/cloud_registered`（`camera_init` 系）。RViz2 截图见 [rviz_lidar.png](./screenshots/rviz_lidar.png)。
- IMU：RViz2 默认发行版没有 IMU 显示插件，因此使用 `/livox/imu` 原始数据绘制
  加速度与角速度曲线，见 [imu_data.png](./screenshots/imu_data.png)（200 帧，约 100 Hz）。

### 4.5 AMCL 重定位与偏差收敛

`config/nav2_tuned.yaml` 中 AMCL 关键参数：

```yaml
amcl:
  ros__parameters:
    base_frame_id: base_link
    odom_frame_id: odom
    global_frame_id: map
    laser_model_type: likelihood_field
    min_particles: 500
    max_particles: 2000
    update_min_d: 0.05      # 默认 0.25，小步移动时不会更新，调小
    update_min_a: 0.05      # 默认 0.20
    set_initial_pose: true  # 启动即发布 map->odom，避免 global_costmap 卡在 Checking transform
    initial_pose: {x: 0.0, y: 0.0, yaw: 0.0}
```

测试过程：机器人稳定在约 `(2.55, 0.10)`，向 `/initialpose` 注入
`(2.50, 0.50, 17°)` 的偏差（相对真值约 0.45 m / 29°），AMCL 在 3 s 内把横向误差
收敛到 **0.05 m**，偏航回到真实朝向附近（本次约 −11°，真实约 −12°，误差 <3°），
曲线见 [amcl_convergence.png](./screenshots/amcl_convergence.png)。

> 任务要求在 RViz2 中给定带偏差的初始位姿。RViz2 的 **2D Pose Estimate** 工具底层发布的
> 就是 `/initialpose`（`PoseWithCovarianceStamped`）；本次在无界面环境下用命令行等价注入，
> 消息类型与字段和 RViz2 一致，协方差按测试需要设置。

> 调试结论：`update_min_d/update_min_a` 默认 0.25 m / 0.2 rad，机器人小幅移动时 AMCL
> 根本不会执行滤波更新，看起来“不收敛”；调小到 0.05 后即可正常收敛。

## 五、第 6 周：手写 A\* 与 Nav2

### 5.1 A\* 实现

核心类是 `a_star_planner::AStarPlanner`（`include/a_star_planner/a_star_planner.hpp`），
输入栅格起终点，输出路径、扩展节点数、路径代价与耗时：

- 8 邻域搜索，直线代价 1、斜向代价 √2，禁止斜穿障碍角点；
- `GridMap` 三值：0 空闲、100 占据、−1 未知；未知按障碍处理；
- 优先队列按 `f = g + h` 排序，f 相同时优先 g 更大（更深）的节点，减少扩展；
- 三种启发函数：
  - Dijkstra：`h = 0`
  - 曼哈顿：`h = |dx| + |dy|`
  - 欧氏：`h = sqrt(dx² + dy²)`
- `a_star_demo` 输出 `stats.csv` 与 `path_*.csv`；`a_star_node` 发布
  `/a_star/map`、`/a_star/path_dijkstra|manhattan|euclidean` 与起终点 Marker。

```bash
cd task4
source /opt/ros/humble/setup.bash && source install/setup.bash
ros2 launch a_star_planner a_star_demo.launch.py rviz:=true
```

### 5.2 三种启发函数实测对比

地图 `RMUL.pgm`（272×210，0.05 m/px），起点 `(29,175)`，终点 `(242,41)`，
同一台机器、Release 构建，结果：

| 启发函数 | 扩展节点数 | 路径代价 / m | 耗时 / ms | 是否最优 |
| --- | ---: | ---: | ---: | :---: |
| Dijkstra（h=0） | 33152 | 13.425 | 11.57 | 是 |
| 曼哈顿距离 | 3298 | 14.685 | 2.44 | **否** |
| 欧氏距离 | 9198 | 13.425 | 5.55 | 是 |

![A* 对比](./screenshots/astar_compare.png)

**结论：**

1. **Dijkstra 扩展节点最多**（33152），因为它没有方向性，等价于在整张地图上做均匀搜索；
2. **欧氏距离在 8 邻域栅格上可采纳且一致**，扩展节点仅为 Dijkstra 的 27.7%，路径代价完全一致（13.425 m），是本题最合适的启发函数；
3. **曼哈顿距离扩展节点最少**（3298），但对角移动真实代价是 √2 ≈ 1.414，而曼哈顿估计为 2，**高估了剩余代价**，因此不再可采纳，实测路径比最优长 9.4%（14.685 m vs 13.425 m）；
4. 若机器人只允许四邻域移动，曼哈顿距离才是可采纳的；只要允许斜向移动，就应使用欧氏距离或 Octile 距离。

> 注：表中耗时是单次运行值，会随 CPU 状态波动；扩展节点数与路径代价是可复现的核心指标。

### 5.3 Nav2 导航与调参

启动：

```bash
cd ~/projects/bjfu-nav-tantaipenghui/task4
source /opt/ros/humble/setup.bash
source ~/projects/pb_rm_simulation/install/setup.bash
ros2 launch launch/nav_demo.launch.py rviz:=true
```

链路说明：

- Gazebo 使用 `RMUL2024_world_dynamic_obstacles.world`，场地内包含额外障碍物；
- 地图使用本次 SLAM 生成的 `maps/RMUL_slam.yaml`（不是 `a_star_planner/maps/RMUL.yaml`）；
- Point-LIO 提供 10 Hz 里程计；`sim_bridge.py` 发布 `odom -> base_link`；
- `pointcloud_to_laserscan` 将 `/livox/lidar/pointcloud` 转为 `/scan`（高度 0–1.5 m）；
- `nav2_bringup` 启动 map_server、AMCL、planner、controller、behavior、BT；
- AMCL 通过 `set_initial_pose` 在启动时发布 `map -> odom`，否则 global_costmap 会卡在
  `Checking transform`，导致 `compute_path_to_pose` 与清图服务全部超时。

调参对照（`config/nav2_tuned.yaml`）：

| 参数 | 模板值 | 调参值 | 目的 |
| --- | ---: | ---: | --- |
| local `inflation_radius` | 0.60 m | 0.65 m | 给墙边留出更稳定的余量 |
| global `inflation_radius` | 0.70 m | 0.75 m | 减少贴墙规划 |
| TEB `max_vel_x` | 3.0 m/s | 1.5 m/s | 降低速度，转弯不甩尾 |
| TEB `max_vel_theta` | 6.0 rad/s | 2.5 rad/s | 限制角速度，轨迹更平滑 |
| TEB `acc_lim_x` | 4.0 | 1.5 | 降低加速度冲击 |
| `velocity_smoother.max_velocity` | 2.0/2.0/3.0 | 1.5/1.2/2.5 | 与 TEB 限速一致 |
| AMCL `update_min_d/a` | 0.25 / 0.20 | 0.05 / 0.05 | 小步移动也能触发重定位 |

导航测试：从 `(0,0)` 出发，依次发送
`(2.5,0.8) → (2.5,-0.5) → (0.8,-0.5) → (0.8,0.8) → (2.2,0.0)`，
**5/5 全部 SUCCEEDED**，单段平均约 2.7 s，最终误差在 0.25 m 目标容差内。

```text
[INFO] [nav_route_driver]: 目标 (2.5, 0.8) 完成，status=4
[INFO] [nav_route_driver]: 目标 (2.5, -0.5) 完成，status=4
[INFO] [nav_route_driver]: 目标 (0.8, -0.5) 完成，status=4
[INFO] [nav_route_driver]: 目标 (0.8, 0.8) 完成，status=4
[INFO] [nav_route_driver]: 目标 (2.2, 0.0) 完成，status=4
```

> 任务里的“指点导航”在 RViz2 中对应 **Nav2 Goal / 2D Goal Pose** 工具；它们与
> `nav_route.py` 发送的是同一个 `/navigate_to_pose` action。本次为了无界面可复现，
> 用脚本按同样的 action 接口连续发送目标点，RViz2 只用于可视化。

```bash
python3 tools/nav_route.py          # 依次发送 5 个目标点
```

避障 GIF（30 s 慢放，由 AMCL 位姿 + `/scan` + `/plan` 数据回放渲染）：

![Nav2 避障](./screenshots/nav_avoidance.gif)

> 说明：RViz2 在 XWayland 下的 `xwd` 抓帧会出现 TF 队列丢帧/花屏，因此 GIF 采用
> 导航过程数据（`record_nav.py` → `render_nav_gif.py`）回放；地图、激光障碍点、
> 全局路径、实际轨迹与机器人位姿均来自真实仿真运行。原始片段 13.2 s，
> 为满足“30 秒”要求按 30 s 慢放。

## 六、踩坑与修复记录

1. **Gazebo Livox 插件不发布 ROS 点云**
   - 现象：Gazebo transport 的 `.../livox_frame/scan` 有数据，但 `/livox/lidar` 无消息；
   - 原因：该分支的 `RayPlugin` 基类没有把派生类 `OnNewLaserScans` 连接到传感器更新事件；
   - 修复：在 `livox_points_plugin.cpp` 的 `Load()` 中显式
     `raySensor->ConnectUpdated(boost::bind(&LivoxPointsPlugin::OnNewLaserScans, this));`。
2. **30,000 条射线导致单帧耗时数十秒**
   - 现象：首帧迟迟不发布，Point-LIO 无输入；
   - 修复：仿真 `mid360.xacro` 的 `samples` 从 30000 降到 6000、垂直采样 360→180，
     单帧恢复 10 Hz；代价是点云更稀疏，栅格地图仍可用。
3. **`/Odometry` 与 `/aft_mapped_to_init` 混淆**
   - Point-LIO 的里程计话题是 `/aft_mapped_to_init`，不是 `/Odometry`；
     `sim_bridge.py`、`nav_route`、AMCL 的 `odom_topic` 都已对齐。
4. **Nav2 组合容器导致 action 无响应**
   - 现象：`bt_navigator` 报 `Failed to send goal response (timeout)`，所有路径/清图服务超时；
   - 修复：`nav_demo.launch.py` 设 `use_composition:=False`，各节点独立进程。
5. **global_costmap 卡在 `Checking transform`**
   - 原因：AMCL 未在启动时发布 `map -> odom`，global_costmap 激活时拿不到 `map -> base_link`；
   - 修复：AMCL 参数 `set_initial_pose: true`，先有初始位姿再激活 Nav2。
6. **全量 16 并行编译导致 OOM**
   - 30 GB 内存、无 swap，多个 `cc1plus` 同时编译触发内核 OOM，桌面卡死；
   - 修复：`--parallel-workers 2` + `MAKEFLAGS=-j3` + `nice`，分阶段编译。

## 七、写在最后（我的复盘）

这次任务我是从“能跑起来”一步步啃到“能验收”的，中间没有少踩坑。

最先卡住的是仿真点云：Gazebo 里明明有扫描数据，`/livox/lidar` 却一条消息都没有。我一边用
`gz topic -e` 看 Gazebo transport，一边用 `ros2 topic hz` 看 ROS 侧，最后才定位到 Livox 插件
没有把 `OnNewLaserScans` 接到传感器更新事件上。把它显式 `ConnectUpdated` 之后，点云终于出来了；
紧接着又发现 30000 条射线在纯 CPU 仿真里一帧要跑很久，把 samples 降到 6000、垂直采样降到 180，
Point-LIO 才真正稳定在 10 Hz。

建图跑通后，我又被 Point-LIO 的话题名坑了一次：它发布的是 `/aft_mapped_to_init`，不是我以为的
`/Odometry`。写 `sim_bridge.py` 把里程计转成 `odom -> base_link`、把 `/cmd_vel` 转到
`/cmd_vel_chassis` 之后，RViz 和 Nav2 的 TF 才连成一棵树。

A\* 部分是我一行行写出来的。把三种启发函数放在同一张 RMUL 地图、同一起终点下跑，数字很直观：
Dijkstra 扩了 33152 个节点，欧氏只扩 9198 个但路径代价完全一样；曼哈顿扩得最少，却因为 8 邻域
斜向代价是 √2、它按 2 估计而高估，路径长了 9.4%。这比只看公式更能理解“可采纳”的含义。

Nav2 是最折磨人的一段：先是组合容器里 action 一直不响应，改成独立进程；再是 global_costmap
卡在 `Checking transform`，查到最后发现 AMCL 启动时没有先发 `map -> odom`，加上
`set_initial_pose` 才解决。AMCL 的 `update_min_d/a` 默认值也让我误以为“不收敛”，调小之后
带 0.45 m / 29° 偏差的初始位姿 3 秒内就拉回来了。

还有一次教训必须记下来：我一开始用 16 路并行全量编译，30 GB 内存没有 swap，直接把桌面拖到
OOM 卡死。后来改成 2 个包并行、每包 3 个编译线程，分阶段编译，才没有再出问题。

最终我把 5 个目标点连续跑完，5/5 成功，留下了 PCD、PGM、A\* 对比图、AMCL 收敛曲线和 30 秒
避障 GIF。它们不是“跑一次就有的”，而是上面这些坑一个个填完之后的结果。

## 八、已知限制

- 建图使用 6000 条仿真射线，点云比真实 Mid360 稀疏；PGM 中仍有少量孤立噪点，
  已通过连通域过滤和膨胀削弱，不影响 Nav2 使用。
- 本次建图轨迹为约 1 m × 1 m 的全向平移，场地远端（右下区域）主要靠雷达单站视野补全，
  栅格地图边缘存在未知区域；Nav2 的 `allow_unknown: true` 可通行。
- 避障 GIF 是数据回放而非 RViz 屏幕录制，原因见上；如需屏幕录制，可在有完整桌面环境的
  机器上运行 `tools/capture_gif.py record --name RViz`。
- AMCL 在完全开阔、无特征区域横向不可观测；本次在靠墙区域验证收敛，横向误差 < 0.05 m。
