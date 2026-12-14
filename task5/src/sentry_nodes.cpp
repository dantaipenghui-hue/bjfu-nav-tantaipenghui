// 哨兵决策行为树：自定义节点实现
#include "sentry_nodes.h"

#include <algorithm>
#include <iostream>

namespace sentry
{

namespace
{

std::chrono::steady_clock::time_point g_epoch = std::chrono::steady_clock::now();
std::mutex g_log_mutex;

std::string nowStamp()
{
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now() - g_epoch)
                      .count();
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%7.3f", ms / 1000.0);
  return buf;
}

}  // namespace

void logLine(const char* tag, const std::string& msg)
{
  std::lock_guard<std::mutex> lock(g_log_mutex);
  std::cout << "[" << nowStamp() << "] " << tag << " | " << msg << std::endl;
}

double secondsSince(const std::chrono::steady_clock::time_point& t0)
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// ---------------------------------------------------------------- 条件节点

IsGameStarted::IsGameStarted(const std::string& name, const BT::NodeConfig& config)
  : BT::ConditionNode(name, config)
{
}

BT::PortsList IsGameStarted::providedPorts()
{
  return {};
}

BT::NodeStatus IsGameStarted::tick()
{
  bool started = false;
  (void)config().blackboard->get("game_started", started);
  const auto status = started ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  if (status != last_)
  {
    logLine("条件", "IsGameStarted -> " + std::string(started ? "SUCCESS" : "FAILURE"));
    last_ = status;
  }
  return status;
}

IsHpLow::IsHpLow(const std::string& name, const BT::NodeConfig& config)
  : BT::ConditionNode(name, config)
{
}

BT::PortsList IsHpLow::providedPorts()
{
  return {BT::InputPort<int>("threshold", 60, "低血量阈值")};
}

BT::NodeStatus IsHpLow::tick()
{
  int hp = GameState::kMaxHp;
  int threshold = 60;
  (void)config().blackboard->get("hp", hp);
  getInput("threshold", threshold);

  const bool low = hp < threshold;
  const auto status = low ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  if (status != last_)
  {
    logLine("条件", "IsHpLow(hp=" + std::to_string(hp) + " < " + std::to_string(threshold) +
                        ") -> " + (low ? "SUCCESS" : "FAILURE"));
    last_ = status;
  }
  return status;
}

HasEnoughAmmo::HasEnoughAmmo(const std::string& name, const BT::NodeConfig& config)
  : BT::ConditionNode(name, config)
{
}

BT::PortsList HasEnoughAmmo::providedPorts()
{
  return {BT::InputPort<int>("min_ammo", 50, "巡逻所需最低弹量")};
}

BT::NodeStatus HasEnoughAmmo::tick()
{
  int ammo = GameState::kMaxAmmo;
  int min_ammo = 50;
  (void)config().blackboard->get("ammo", ammo);
  getInput("min_ammo", min_ammo);

  const bool enough = ammo >= min_ammo;
  const auto status = enough ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  if (status != last_)
  {
    logLine("条件", "HasEnoughAmmo(ammo=" + std::to_string(ammo) + " >= " +
                        std::to_string(min_ammo) + ") -> " + (enough ? "SUCCESS" : "FAILURE"));
    last_ = status;
  }
  return status;
}

// ---------------------------------------------------------------- 裁判 Mock

RefereeMockNode::RefereeMockNode(const std::string& name, const BT::NodeConfig& config,
                                 std::shared_ptr<GameState> state)
  : BT::SyncActionNode(name, config), state_(std::move(state))
{
}

BT::PortsList RefereeMockNode::providedPorts()
{
  return {};
}

BT::NodeStatus RefereeMockNode::tick()
{
  // 1) 结算“裁判系统下发的受击伤害”
  const int damage = state_->pending_damage.exchange(0);
  if (damage > 0)
  {
    const int hp_before = state_->hp.load();
    const int hp_after = std::max(0, hp_before - damage);
    state_->hp = hp_after;
    logLine("裁判", "受到攻击 -" + std::to_string(damage) + " HP：" + std::to_string(hp_before) +
                        " -> " + std::to_string(hp_after));
  }

  // 2) 把裁判数据发布到黑板（等价于真实比赛里订阅裁判系统话题）
  config().blackboard->set("hp", state_->hp.load());
  config().blackboard->set("ammo", state_->ammo.load());
  config().blackboard->set("game_started", state_->game_started.load());
  return BT::NodeStatus::SUCCESS;
}

// ---------------------------------------------------------------- 动作节点

SimMotionAction::SimMotionAction(const std::string& name, const BT::NodeConfig& config,
                                 std::shared_ptr<GameState> state, const std::string& action_desc,
                                 double default_duration)
  : BT::StatefulActionNode(name, config),
    state_(std::move(state)),
    action_desc_(action_desc),
    default_duration_(default_duration)
{
}

BT::PortsList SimMotionAction::providedPorts()
{
  return {BT::InputPort<double>("duration", 0.0, "模拟移动耗时(秒)，<=0 使用节点默认值")};
}

BT::NodeStatus SimMotionAction::onStart()
{
  double port_duration = 0.0;
  getInput("duration", port_duration);
  duration_ = port_duration > 0.0 ? port_duration : default_duration_;
  t_start_ = std::chrono::steady_clock::now();
  next_log_t_ = 1.0;
  char start_msg[64];
  std::snprintf(start_msg, sizeof(start_msg), "%.1f", duration_);
  logLine("动作", action_desc_ + "：开始执行（预计 " + start_msg + " 秒）");
  return BT::NodeStatus::RUNNING;
}

BT::NodeStatus SimMotionAction::onRunning()
{
  const double elapsed = secondsSince(t_start_);
  if (elapsed >= duration_)
  {
    char done_msg[64];
    std::snprintf(done_msg, sizeof(done_msg), "%.2f", elapsed);
    logLine("动作", action_desc_ + "：到达目标点，用时 " + done_msg + " 秒");
    onArrived();
    return BT::NodeStatus::SUCCESS;
  }
  if (elapsed >= next_log_t_)
  {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f/%.1f s", elapsed, duration_);
    logLine("动作", action_desc_ + "：执行中 " + buf);
    next_log_t_ += 1.0;
  }
  return BT::NodeStatus::RUNNING;
}

void SimMotionAction::onHalted()
{
  char halt_msg[64];
  std::snprintf(halt_msg, sizeof(halt_msg), "%.2f", secondsSince(t_start_));
  logLine("中断", action_desc_ + "：执行 " + halt_msg + " 秒后被抢占（halt）");
}

void GoToSupply::onArrived()
{
  state_->hp = GameState::kMaxHp;
  state_->ammo = GameState::kMaxAmmo;
  state_->supply_visits++;
  logLine("补给", "补给完成：HP 回满 " + std::to_string(GameState::kMaxHp) + "，弹量补满 " +
                      std::to_string(GameState::kMaxAmmo));
}

}  // namespace sentry
