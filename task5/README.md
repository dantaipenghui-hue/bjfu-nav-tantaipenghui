# 任务五：Hello Decision（第 7 周）

> BJFU 森林狼战队算法组培训 · 个人仓库 task5
> 环境：Ubuntu 22.04 + BehaviorTree.CPP 4.6.2 + Groot2 1.10.0

用 **BehaviorTree.CPP v4** 和 **Groot2** 把哨兵的战术选择写成行为树：未开赛待命 → 赛中低血量立即打断去补给 → 有弹巡逻中心 / 无弹退回基地，并用终端注入血量与弹量验证分支实时切换。

## 一、验收对照

| 图中要求 | 完成情况 | 证据 |
| --- | --- | --- |
| 编译安装 BehaviorTree.CPP（v4）与 Groot2 可视化软件 | BT.CPP **4.6.2** 源码编译安装到 `~/.local`（开启 ZeroMQ/Groot2 接口）；Groot2 **1.10.0** AppImage 可直接打开本仓库 XML | [groot2_tree.png](./screenshots/groot2_tree.png) |
| 自定义条件节点 IsGameStarted / IsHpLow / HasEnoughAmmo | 读黑板 `game_started` / `hp` / `ammo`，阈值走输入端口 | [sentry_nodes.cpp](./src/sentry_nodes.cpp) |
| 自定义动作节点 GoToSupply / PatrolCenter / DefendBase | 继承 `BT::StatefulActionNode`，返回 RUNNING 模拟底盘移动，被抢占时 `onHalted()` 打印中断日志 | [sentry_nodes.cpp](./src/sentry_nodes.cpp) |
| 用 Groot2 搭建哨兵决策树并导出 `.xml` | [sentry_decision.xml](./config/sentry_decision.xml)，内嵌 `<TreeNodesModel>`，Groot2 打开不弹 Model Importer | 本文第二节 |
| 主程序加载 XML，终端或 RefereeMockNode 动态改血量/弹量，验证分支实时跳转 | `RefereeMockNode` 每帧把裁判数据写进黑板；终端 `start / end / hp / ammo / hit / auto` 实时改状态 | [demo_run.log](./logs/demo_run.log)、[auto_mode.log](./logs/auto_mode.log) |
| 正确加载 XML 并随状态变化实时切换 | 受击后同一个 tick（50 ms）内巡逻被 halt 并切到补给；缺弹立即转守家；`end` 立即回待命 | [demo_run.log](./logs/demo_run.log) |
| README 附 Groot2 截图与日志，并说明 Reactive 的作用 | 截图、日志见上，说明见第六节 | 本文 |

## 二、目录结构

```text
task5/
├── README.md                     # 本文件
├── CMakeLists.txt                # CMake 构建脚本
├── config/
│   └── sentry_decision.xml       # 行为树（含 TreeNodesModel，Groot2 可直接打开）
├── include/
│   └── sentry_nodes.h            # 自定义节点与全局 GameState 声明
├── src/
│   ├── sentry_nodes.cpp          # 条件 / 动作 / 裁判 Mock 节点实现
│   └── main.cpp                  # 加载 XML、20 Hz tick、终端命令与日志
├── screenshots/
│   └── groot2_tree.png           # Groot2 中的决策树
└── logs/
    ├── demo_run.log              # 手动场景：受击 / 缺弹 / 结束比赛
    └── auto_mode.log             # 自动模拟：巡逻→守家→补给→巡逻
```

## 三、环境与依赖

- Ubuntu 22.04、g++ 11.4、CMake 3.22、libzmq 4.3.4（BT.CPP 的 Groot2 接口依赖）
- BehaviorTree.CPP **4.6.2**：源码编译后 `cmake --install` 到 `~/.local`
- Groot2 **1.10.0**：官网 AppImage（https://www.behaviortree.dev/groot/ ），本机软链为 `~/.local/bin/groot2`

```bash
# 依赖（一次性）
git clone --depth 1 --branch 4.6.2 --recurse-submodules --shallow-submodules \
  https://github.com/BehaviorTree/BehaviorTree.CPP.git
cd BehaviorTree.CPP
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=$HOME/.local \
  -DBTCPP_UNIT_TESTS=OFF -DBTCPP_EXAMPLES=OFF -DBTCPP_BUILD_TOOLS=OFF
cmake --build build -j6 && cmake --install build

# 本任务
cd task5
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/.local
cmake --build build -j4

./build/sentry_bt --tree config/sentry_decision.xml   # 交互模式
./build/sentry_bt --auto --tree config/sentry_decision.xml   # 自动模拟
```

可选参数：`--auto`（启动即开启自动模拟）、`--tick-ms <毫秒>`（默认 50）、`--print-models`（重新导出 `<TreeNodesModel>`）。

## 四、行为树设计

![Groot2 中的哨兵决策树](./screenshots/groot2_tree.png)

优先级从左到右、从高到低：

1. **未开赛基地待命**：`IsGameStarted` 失败时走最右分支 `DefendBase(未开赛基地待命)`。
2. **低血优先补给**：赛中 `IsHpLow(hp < 60)` 成功即进入 `GoToSupply`，正在巡逻也会被立即打断。
3. **有弹巡逻**：`HasEnoughAmmo(ammo >= 50)` 成功则 `PatrolCenter` 巡逻中心区域（6 s 一圈）。
4. **缺弹退回基地**：弹量不足时 `DefendBase(缺弹退回基地)` 驻守。

`RefereeMockNode` 放在整棵树之前，每帧把“裁判数据”发布到黑板，等价于真实比赛里订阅裁判系统话题；比赛开始/结束、血量、弹量都由它同步。

| 节点 | 类型 | 端口 | 行为 |
| --- | --- | --- | --- |
| `IsGameStarted` | 条件 | 无 | 读黑板 `game_started`，未开赛返回 FAILURE |
| `IsHpLow` | 条件 | `threshold`(int, 60) | 读黑板 `hp`，低于阈值返回 SUCCESS |
| `HasEnoughAmmo` | 条件 | `min_ammo`(int, 50) | 读黑板 `ammo`，不低于下限返回 SUCCESS |
| `RefereeMockNode` | 动作（同步） | 无 | 结算待处理伤害，把 hp/ammo/game_started 写入黑板 |
| `GoToSupply` | 动作（异步） | `duration`(double, 4.0) | 去补给区，到达后 HP 回满、弹量补满 |
| `PatrolCenter` | 动作（异步） | `duration`(double, 6.0) | 巡逻中心，到达后重新展开巡逻 |
| `DefendBase` | 动作（异步） | `duration`(double, 5.0) | 退回基地防守；未开赛待命复用同一节点 |

动作节点每 1 s 打印一次进度，`onHalted()` 会打印“执行 X 秒后被抢占”，这是抢占式切换最直接的证据。

## 五、运行与交互

| 命令 | 说明 |
| --- | --- |
| `start` / `end` | 比赛开始 / 结束（未开赛回到待命） |
| `hp 50` | 直接设置血量（0~200） |
| `ammo 40` | 直接设置弹量（0~300） |
| `hit 150` | 模拟一次受击扣血 |
| `auto on/off` | 自动模拟：每 2 s 扣 15 HP、每 1 s 消耗 20 发 |
| `status` / `help` / `quit` | 打印状态 / 帮助 / 退出 |

## 六、验证记录

`logs/demo_run.log`（手动场景，节选）：

```text
[  0.000] 条件 | IsGameStarted -> FAILURE
[  0.000] 动作 | 退回基地防守：开始执行（预计 5.0 秒）     <- 未开赛待命
[  2.000] 命令 | 比赛开始
[  2.000] 动作 | 巡逻中心区域：开始执行（预计 6.0 秒）
[  2.000] 中断 | 退回基地防守：执行 2.00 秒后被抢占（halt）
[  6.000] 裁判 | 受到攻击 -150 HP：200 -> 50
[  6.000] 条件 | IsHpLow(hp=50 < 60) -> SUCCESS
[  6.000] 动作 | 前往补给区：开始执行（预计 4.0 秒）
[  6.000] 中断 | 巡逻中心区域：执行 4.00 秒后被抢占（halt）  <- 巡逻途中被低血打断
[ 10.050] 补给 | 补给完成：HP 回满 200，弹量补满 300
[ 10.100] 动作 | 巡逻中心区域：开始执行（预计 6.0 秒）
[ 13.050] 条件 | HasEnoughAmmo(ammo=40 >= 50) -> FAILURE
[ 13.050] 中断 | 巡逻中心区域：执行 2.95 秒后被抢占（halt）
[ 13.050] 动作 | 退回基地防守：开始执行（预计 5.0 秒）     <- 缺弹退回基地
[ 19.050] 条件 | IsHpLow(hp=50 < 60) -> SUCCESS
[ 19.050] 中断 | 退回基地防守：执行 0.90 秒后被抢占（halt）
[ 25.050] 条件 | IsGameStarted -> FAILURE
[ 25.050] 中断 | 巡逻中心区域：执行 1.90 秒后被抢占（halt）
[ 25.050] 动作 | 退回基地防守：开始执行（预计 5.0 秒）     <- 比赛结束，回到待命
```

`logs/auto_mode.log`（`--auto`）连续跑完一圈：巡逻 → 13.0 s 弹量 40 触发缺弹守家 → 20.0 s 血量 50 触发补给 → 24.0 s 补给完成回到巡逻，每次切换都在 50 ms 内完成并留下 halt 日志。

### 为什么 Reactive 节点能解决“巡逻途中挨打不及时逃跑”

普通 `Fallback`/`Sequence` 一旦某个子树返回 RUNNING（例如正在巡逻），在它结束前不会回头重新检查前面的高优先级条件，哨兵只能等巡逻跑完才“发现”自己快没血了。
`ReactiveFallback` / `ReactiveSequence` 每帧都从头重新评估前面的条件，`IsHpLow` 一旦为真，正在 RUNNING 的巡逻分支会被立刻 `halt()`，同一次 tick 内切到 `GoToSupply`——本工程 20 Hz 下就是 50 ms 内反应，`onHalted()` 的“执行 4.00 秒后被抢占”日志说明打断是真实发生的，而不是等巡逻结束。

## 七、踩坑记录

- **根节点用普通 `Sequence` 会导致裁判数据只刷新一次**：首个子节点 `RefereeMockNode` 返回 SUCCESS 后，普通 Sequence 下一帧直接续跑后面的子树，不再回头 tick 它，黑板就一直停在初始值。改成 `ReactiveSequence` 后每帧都会重新 tick 裁判 Mock。
- **Groot2 打开自定义节点的 XML 会弹 Model Importer**：在 `BehaviorTreeFactory` 注册好节点后用 `BT::writeTreeNodesModelXML(factory)` 导出 `<TreeNodesModel>` 内嵌进 XML，Groot2 就能识别节点类型、端口和描述，不会再把节点当成未知类型。
- **Groot2 1.10 打开文件的参数**：`groot2 --file <xml>`；截图可用 `--screenshot <png> --delay <ms>`，方便在无人值守时留证据。
