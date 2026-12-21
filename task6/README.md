# 综合任务（导航 · 第 8 周）：哨兵自主巡航决策系统

> BJFU 森林狼战队算法组培训 · 个人仓库 task6
> 环境：Ubuntu 22.04 + ROS 2 Humble + Nav2 + Gazebo Classic + BehaviorTree.CPP 4.6.2

把任务三的裁判交互、任务四的“SLAM + Nav2 导航”和任务五的“BehaviorTree 决策”串成一个闭环：
**开局自动出击中心点 → 途中血量被打到 25 触发打断回防 → 补给区调用 `/supply_hp` 回满血 → 再出击**。

## 一、验收对照

| 图中要求 | 完成情况 | 证据 |
| --- | --- | --- |
| 任务五行为树封装为 `SentryDecisionNode`，订阅 referee 状态话题写黑板 | `rm_decision` 内 `SentryDecisionNode` 订阅 `/referee/robot_status`，`RefereeStateSync` 每帧把 hp/ammo/game_started 写进 Blackboard 后再 tick 行为树 | [sentry_decision_node.cpp](./ros2_ws/src/rm_decision/src/sentry_decision_node.cpp)、[bt_nodes.cpp](./ros2_ws/src/rm_decision/src/bt_nodes.cpp) |
| 异步导航 `NavToPoseAction`（继承 `BT::StatefulActionNode`），调用 `/navigate_to_pose`，切换时取消当前目标 | 异步发送 Nav2 目标并轮询结果；被更高优先级分支抢占时 `async_cancel_all_goals()` 取消；失败自动退避重试 | [bt_nodes.cpp](./ros2_ws/src/rm_decision/src/bt_nodes.cpp) |
| 仿真跑通“出击 → 低血打断回防 → `/supply_hp` 回满 → 再出击”闭环 | Gazebo + Point-LIO + slam_toolbox + Nav2 下实测通过，血量为 25 时同一次 tick 内打断巡逻目标并转回防 | [closed_loop.log](./logs/closed_loop.log)、[sentry_loop.gif](./screenshots/sentry_loop.gif) |
| 至少拆分为 `rm_referee_mock`、`rm_decision`、`rm_bringup` 三个功能包，`colcon build` 编译 | 三个 ament_cmake 功能包，`colcon build --symlink-install` 通过 | [ros2_ws/src](./ros2_ws/src) |
| README 写清楚依赖、编译启动步骤、行为树结构图和完整闭环仿真 GIF | 本文件 + [Groot2 结构图](./screenshots/groot2_tree.png) + [闭环 GIF](./screenshots/sentry_loop.gif) | 本文 |

## 二、目录结构

```text
task6/
├── README.md                        # 本文件
├── ros2_ws/
│   └── src/
│       ├── rm_referee_mock/         # 裁判系统模拟
│       │   ├── msg/RobotStatus.msg  # 比赛阶段 / 血量 / 弹量
│       │   ├── srv/SupplyHp.srv     # /supply_hp 回血服务
│       │   └── src/referee_mock_node.cpp
│       ├── rm_decision/             # 行为树决策
│       │   ├── config/sentry_decision.xml  # 行为树 XML（含 TreeNodesModel）
│       │   ├── include/rm_decision/        # RefereeState / BT 节点 / 决策节点
│       │   └── src/                       # 决策节点主程序、Nav2 动作、补给服务
│       └── rm_bringup/              # 启动与配置
│           ├── launch/sentry_bringup.launch.py
│           ├── config/              # Nav2 参数、slam_toolbox 参数
│           ├── maps/                # RMUL 栅格地图（备用静态图层）
│           └── scripts/             # sim_bridge / 录制 / GIF 渲染
├── logs/closed_loop.log             # 一次完整闭环的决策日志
└── screenshots/
    ├── groot2_tree.png              # Groot2 中的行为树
    └── sentry_loop.gif              # 闭环仿真 GIF
```

## 三、环境与依赖

- ROS 2 Humble：`nav2_bringup`、`slam_toolbox`、`gazebo_ros`、`pointcloud_to_laserscan`、`rviz2`
- `pb_rm_simulation`（RMUL 赛场仿真，含 `point_lio`、`rm_nav_bringup` 的哨兵模型）
- BehaviorTree.CPP **4.6.2**（Groot2 接口已开启，安装在 `~/.local`）
- Python：`rclpy`、`numpy`、`matplotlib`、`Pillow`

```bash
# BehaviorTree.CPP 4.6.2（一次性）
git clone --depth 1 --branch 4.6.2 --recurse-submodules --shallow-submodules \
  https://github.com/BehaviorTree/BehaviorTree.CPP.git
cd BehaviorTree.CPP
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local \
  -DBTCPP_UNIT_TESTS=OFF -DBTCPP_EXAMPLES=OFF -DBTCPP_BUILD_TOOLS=OFF
cmake --build build -j6 && cmake --install build
```

`rm_decision` 的 CMake 会把 `$HOME/.local` 加入前缀路径，因此无需改环境变量。

## 四、编译与启动

```bash
source /opt/ros/humble/setup.bash
source ~/projects/pb_rm_simulation/install/setup.bash
cd task6/ros2_ws
colcon build --symlink-install
source install/setup.bash

ros2 launch rm_bringup sentry_bringup.launch.py            # 无界面
ros2 launch rm_bringup sentry_bringup.launch.py rviz:=true  # 需要 RViz2 时
```

启动后自动场景（时间以 launch 起算）：

| 时间 | 事件 |
| --- | --- |
| 0 s | Gazebo 赛场 + 哨兵、Point-LIO、`/scan`、slam_toolbox 在线建图 |
| 8 s | Nav2 导航栈启动（`navigation_launch.py`，定位由 slam_toolbox 提供） |
| 18 s | 裁判模拟节点、决策节点启动；2 s 后比赛开始（`game_progress=4`） |
| 开赛 +6 s | 裁判注入“被命中”：HP 200 → 25，触发低血回防 |
| 之后 | 行为树在 50 ms 内取消出击目标，改导航到补给区 `(0.5, 0.0)` → `/supply_hp` 回血 → 再出击中心点 `(3.0, 0.0)` |

## 五、行为树结构

![Groot2 中的行为树](./screenshots/groot2_tree.png)

优先级从左到右：未开赛待命 > 低血回防补给 > 有弹出击 > 缺弹回防。

| 节点 | 类型 | 端口 | 说明 |
| --- | --- | --- | --- |
| `RefereeStateSync` | 动作（同步） | 无 | 把订阅到的裁判数据写入黑板 |
| `IsGameStarted` | 条件 | 无 | `game_progress >= 4` 视为比赛中 |
| `IsHpLow` | 条件 | `threshold`(int, 60) | 低血触发回防 |
| `HasEnoughAmmo` | 条件 | `min_ammo`(int, 50) | 弹量是否足够出击 |
| `NavToPoseAction` | 动作（异步） | `x`,`y`,`yaw`,`frame_id`,`timeout` | 调 `/navigate_to_pose`，抢占时取消目标，失败退避重试 |
| `CallSupplyHp` | 动作（异步） | `amount`(int, 200) | 到达补给区后调用 `/supply_hp` |
| `HoldPosition` | 动作（异步） | `duration`(double) | 原地待命，避免对同一目标反复下发 |

### 接口约定

| 接口 | 类型 | 说明 |
| --- | --- | --- |
| `/referee/robot_status` | `rm_referee_mock/msg/RobotStatus` | 比赛阶段、当前/最大血量、剩余弹量 |
| `/supply_hp` | `rm_referee_mock/srv/SupplyHp` | 补给区回血（请求点数 → 成功、当前血量） |
| `/navigate_to_pose` | `nav2_msgs/action/NavigateToPose` | Nav2 导航动作 |
| `/decision/active_action` | `std_msgs/msg/String` | 当前 RUNNING 的行为树节点，供录制与调试 |

## 六、闭环验证

日志节选（[logs/closed_loop.log](./logs/closed_loop.log)）：

```text
[INFO] [referee_mock_node]: 比赛开始（game_progress=4），哨兵开始自主决策
[INFO] [sentry_decision_node]: [动作] 出击中心点：下发导航目标 (3.00, 0.00)
[WARN] [referee_mock_node]: 哨兵在前往中心点途中被命中：HP 200 -> 25（触发低血回防）
[WARN] [sentry_decision_node]: [条件] 血量 25 < 阈值 60：低血，立即回防补给
[INFO] [sentry_decision_node]: [动作] 回防补给区：下发导航目标 (0.50, 0.00)
[WARN] [sentry_decision_node]: [中断] 出击中心点：被更高优先级分支抢占，取消当前导航目标
[INFO] [sentry_decision_node]: [动作] 回防补给区：目标已被 Nav2 接受
[INFO] [sentry_decision_node]: [动作] 回防补给区：到达目标 (0.50, 0.00)
[INFO] [sentry_decision_node]: [补给] 抵达补给区，调用 /supply_hp 回血
[INFO] [sentry_decision_node]: [补给] 回血完成，当前 HP=200
```

从 `被命中` 到 `[中断]` 只隔 8 ms（同一次 50 ms tick 内完成抢占），随后 Nav2 目标被取消并改发补给区目标。

![闭环仿真 GIF](./screenshots/sentry_loop.gif)

GIF 由 `/scan`、里程计、`/plan` 与 `/decision/active_action` 录制后渲染，画面左上角同步显示血量和当前行为树节点，可以看到：
出击中心点（HP 200）→ 返回补给区（HP 25，红色告警框）→ 补给回血（HP 200）→ 再次前往中心点。

## 七、设计与踩坑记录

- **ReactiveSequence 里不能直接放连续动作**：最初把 `NavToPose → CallSupplyHp` 直接挂在 ReactiveSequence 下，导航成功后下一帧会重新 tick 导航节点，把正在执行的补给调用打断。改成
  `ReactiveSequence(IsHpLow, Sequence(导航, 补给, 待命))`：外层条件每帧重估，内层 Sequence 保留执行记忆。
- **切换目标必须取消 Nav2 目标**：`onHalted()` 里调用 `async_cancel_all_goals()`，否则旧目标仍在执行，哨兵会出现“边回防边往中心点走”的抖动。
- **在线 SLAM 代替预存地图**：Nav2 的 global costmap 改为 12 m 滚动窗口、未知区域按可通行处理，避免 slam_toolbox 建图范围变化时目标点落在 costmap 外（`worldToMap failed`）。`width/height` 单位是栅格数，写 `12.0` 会让 planner_server 因参数类型不符直接退出。
- **导航偶尔 code=5**：目标下发瞬间 costmap 尚未更新完成会 abort 一次，`NavToPoseAction` 内置 1.5 s 退避、最多 5 次重试，日志里能看到“第 1 次重试”后正常到达。
- **Gazebo 启动时序**：`spawn_entity.py` 默认 30 s 超时，本机首次加载模型偶尔超时，已在 launch 里延迟 3 s 并放宽到 120 s；仿真进程被杀后残留的 `/dev/shm/fastrtps_*` 会让 Nav2 生命周期卡住，启动脚本里先清理。

## 八、重新录制 GIF

```bash
source /opt/ros/humble/setup.bash
source ~/projects/pb_rm_simulation/install/setup.bash
source task6/ros2_ws/install/setup.bash

ros2 launch rm_bringup sentry_bringup.launch.py &     # 启动仿真
python3 task6/ros2_ws/src/rm_bringup/scripts/record_loop.py \
  --seconds 80 --output /tmp/sentry_loop.json         # 录制
python3 task6/ros2_ws/src/rm_bringup/scripts/render_loop_gif.py \
  --record /tmp/sentry_loop.json --output task6/screenshots/sentry_loop.gif \
  --fps 4 --duration 36                               # 渲染 GIF
```

相关任务：[task3 裁判交互](../task3/README.md)、[task4 SLAM & Planning](../task4/README.md)、[task5 Hello Decision](../task5/README.md)。
