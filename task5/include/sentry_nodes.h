// 哨兵决策行为树：自定义条件节点 / 动作节点 / 裁判数据 Mock 节点
#pragma once

#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/condition_node.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>

namespace sentry
{

// 全局唯一的“裁判系统数据源”，终端与自动模拟都只写这里，
// 再由 RefereeMockNode 每帧灌入黑板（模拟裁判系统串口/ROS 话题下发）。
struct GameState
{
  static constexpr int kMaxHp = 200;
  static constexpr int kMaxAmmo = 300;

  std::atomic<int> hp{kMaxHp};
  std::atomic<int> ammo{kMaxAmmo};
  std::atomic<bool> game_started{false};
  std::atomic<int> pending_damage{0};  // 待结算的受击伤害
  std::atomic<int> supply_visits{0};   // 进补给区次数，用于日志统计

  void reset()
  {
    hp = kMaxHp;
    ammo = kMaxAmmo;
    game_started = false;
    pending_damage = 0;
    supply_visits = 0;
  }
};

// 线程安全的带时间戳日志（毫秒精度足够观察行为树切换）
void logLine(const char* tag, const std::string& msg);

// 供动作节点记录“本节点被中断”的耗时
double secondsSince(const std::chrono::steady_clock::time_point& t0);

// ---------------- 条件节点 ----------------

// 比赛是否已开始（读取黑板 game_started）
class IsGameStarted : public BT::ConditionNode
{
public:
  IsGameStarted(const std::string& name, const BT::NodeConfig& config);
  static BT::PortsList providedPorts();
  BT::NodeStatus tick() override;

private:
  BT::NodeStatus last_{BT::NodeStatus::IDLE};
};

// 血量是否低于阈值（读取黑板 hp，默认阈值 60）
class IsHpLow : public BT::ConditionNode
{
public:
  IsHpLow(const std::string& name, const BT::NodeConfig& config);
  static BT::PortsList providedPorts();
  BT::NodeStatus tick() override;

private:
  BT::NodeStatus last_{BT::NodeStatus::IDLE};
};

// 弹量是否充足（读取黑板 ammo，默认下限 50）
class HasEnoughAmmo : public BT::ConditionNode
{
public:
  HasEnoughAmmo(const std::string& name, const BT::NodeConfig& config);
  static BT::PortsList providedPorts();
  BT::NodeStatus tick() override;

private:
  BT::NodeStatus last_{BT::NodeStatus::IDLE};
};

// ---------------- 动作节点 ----------------

// 裁判系统 Mock：每帧把 GameState 同步到黑板，并结算模拟受击伤害
class RefereeMockNode : public BT::SyncActionNode
{
public:
  RefereeMockNode(const std::string& name, const BT::NodeConfig& config,
                  std::shared_ptr<GameState> state);
  static BT::PortsList providedPorts();
  BT::NodeStatus tick() override;

private:
  std::shared_ptr<GameState> state_;
};

// 模拟底盘移动类动作基类：占据若干秒，期间返回 RUNNING，
// 被打断时 onHalted() 打印中断日志（这是 Reactive 生效的关键证据）
class SimMotionAction : public BT::StatefulActionNode
{
public:
  SimMotionAction(const std::string& name, const BT::NodeConfig& config,
                  std::shared_ptr<GameState> state, const std::string& action_desc,
                  double default_duration);

  static BT::PortsList providedPorts();
  BT::NodeStatus onStart() override;
  BT::NodeStatus onRunning() override;
  void onHalted() override;

protected:
  // 到达目标点后调用，默认什么也不做
  virtual void onArrived() {}

  std::shared_ptr<GameState> state_;
  std::string action_desc_;
  double default_duration_;
  double duration_{0.0};
  std::chrono::steady_clock::time_point t_start_;
  double next_log_t_{0.0};
};

// 前往补给区：到达后回满血、补满弹
class GoToSupply : public SimMotionAction
{
public:
  using SimMotionAction::SimMotionAction;

protected:
  void onArrived() override;
};

// 巡逻中心区域：到达后重新规划（子树每帧重新展开即继续巡逻）
class PatrolCenter : public SimMotionAction
{
public:
  using SimMotionAction::SimMotionAction;
};

// 退回/驻守基地：未开赛待命也复用该节点
class DefendBase : public SimMotionAction
{
public:
  using SimMotionAction::SimMotionAction;
};

}  // namespace sentry
