#include "rm_decision/bt_nodes.hpp"

#include <cmath>
#include <memory>
#include <sstream>
#include <string>

namespace rm_decision
{

namespace
{

std::string fmt(double value)
{
  std::ostringstream oss;
  oss.precision(2);
  oss << std::fixed << value;
  return oss.str();
}

}  // namespace

// ---------------------------------------------------------------- 裁判数据同步

RefereeStateSync::RefereeStateSync(
  const std::string & name, const BT::NodeConfig & config,
  rclcpp::Node::SharedPtr node, std::shared_ptr<RefereeState> state)
: BT::SyncActionNode(name, config), node_(std::move(node)), state_(std::move(state))
{
}

BT::NodeStatus RefereeStateSync::tick()
{
  const auto snapshot = state_->get();
  if (!has_last_ || snapshot.hp != last_.hp || snapshot.ammo != last_.ammo ||
    snapshot.game_started != last_.game_started)
  {
    RCLCPP_INFO(
      node_->get_logger(), "[裁判] HP %d/%d | 弹量 %d | 比赛 %s",
      snapshot.hp, snapshot.max_hp, snapshot.ammo,
      snapshot.game_started ? "进行中" : "未开始");
    last_ = snapshot;
    has_last_ = true;
  }

  config().blackboard->set("hp", snapshot.hp);
  config().blackboard->set("ammo", snapshot.ammo);
  config().blackboard->set("game_started", snapshot.game_started);
  return BT::NodeStatus::SUCCESS;
}

// ---------------------------------------------------------------- 条件节点

IsGameStarted::IsGameStarted(
  const std::string & name, const BT::NodeConfig & config, rclcpp::Node::SharedPtr node)
: BT::ConditionNode(name, config), node_(std::move(node))
{
}

BT::NodeStatus IsGameStarted::tick()
{
  bool started = false;
  (void)config().blackboard->get("game_started", started);
  if (!has_last_ || started != last_) {
    RCLCPP_INFO(
      node_->get_logger(), "[条件] 比赛%s", started ? "已开始" : "未开始（基地待命）");
    last_ = started;
    has_last_ = true;
  }
  return started ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
}

IsHpLow::IsHpLow(
  const std::string & name, const BT::NodeConfig & config, rclcpp::Node::SharedPtr node)
: BT::ConditionNode(name, config), node_(std::move(node))
{
}

BT::PortsList IsHpLow::providedPorts()
{
  return {BT::InputPort<int>("threshold", 60, "低血量阈值")};
}

BT::NodeStatus IsHpLow::tick()
{
  int hp = 200;
  int threshold = 60;
  (void)config().blackboard->get("hp", hp);
  getInput("threshold", threshold);

  const bool low = hp < threshold;
  if (!has_last_ || low != last_) {
    RCLCPP_WARN(
      node_->get_logger(), "[条件] 血量 %d %s 阈值 %d：%s", hp, low ? "<" : ">=", threshold,
      low ? "低血，立即回防补给" : "血量正常");
    last_ = low;
    has_last_ = true;
  }
  return low ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
}

HasEnoughAmmo::HasEnoughAmmo(
  const std::string & name, const BT::NodeConfig & config, rclcpp::Node::SharedPtr node)
: BT::ConditionNode(name, config), node_(std::move(node))
{
}

BT::PortsList HasEnoughAmmo::providedPorts()
{
  return {BT::InputPort<int>("min_ammo", 50, "巡逻所需最低弹量")};
}

BT::NodeStatus HasEnoughAmmo::tick()
{
  int ammo = 300;
  int min_ammo = 50;
  (void)config().blackboard->get("ammo", ammo);
  getInput("min_ammo", min_ammo);

  const bool enough = ammo >= min_ammo;
  if (!has_last_ || enough != last_) {
    RCLCPP_INFO(
      node_->get_logger(), "[条件] 弹量 %d，%s巡逻阈值 %d", ammo, enough ? "满足" : "低于",
      min_ammo);
    last_ = enough;
    has_last_ = true;
  }
  return enough ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
}

// ---------------------------------------------------------------- 导航动作

NavToPoseAction::NavToPoseAction(
  const std::string & name, const BT::NodeConfig & config,
  rclcpp::Node::SharedPtr node, ActionClient::SharedPtr client)
: BT::StatefulActionNode(name, config), node_(std::move(node)), client_(std::move(client))
{
}

BT::PortsList NavToPoseAction::providedPorts()
{
  return {
    BT::InputPort<double>("x", 0.0, "目标点 x（米）"),
    BT::InputPort<double>("y", 0.0, "目标点 y（米）"),
    BT::InputPort<double>("yaw", 0.0, "目标朝向（弧度）"),
    BT::InputPort<std::string>("frame_id", "map", "目标点坐标系"),
    BT::InputPort<double>("timeout", 120.0, "导航超时时间（秒）"),
  };
}

BT::NodeStatus NavToPoseAction::onStart()
{
  double x = 0.0;
  double y = 0.0;
  double yaw = 0.0;
  double timeout = 120.0;
  std::string frame_id = "map";
  getInput("x", x);
  getInput("y", y);
  getInput("yaw", yaw);
  getInput("timeout", timeout);
  getInput("frame_id", frame_id);

  timeout_sec_ = timeout;
  target_ = "(" + fmt(x) + ", " + fmt(y) + ")";
  retries_ = 0;
  sent_ = false;
  next_send_time_ = node_->now();
  server_warned_ = false;
  goal_handle_.reset();
  goal_future_ = std::shared_future<GoalHandle::SharedPtr>();
  result_future_ = std::shared_future<GoalHandle::WrappedResult>();

  goal_ = nav2_msgs::action::NavigateToPose::Goal();
  goal_.pose.header.frame_id = frame_id;
  goal_.pose.header.stamp = node_->now();
  goal_.pose.pose.position.x = x;
  goal_.pose.pose.position.y = y;
  goal_.pose.pose.orientation.z = std::sin(yaw * 0.5);
  goal_.pose.pose.orientation.w = std::cos(yaw * 0.5);

  RCLCPP_INFO(
    node_->get_logger(), "[动作] %s：下发导航目标 %s", name().c_str(), target_.c_str());
  sendGoal();
  return BT::NodeStatus::RUNNING;
}

bool NavToPoseAction::sendGoal()
{
  if (!client_->action_server_is_ready()) {
    if (!server_warned_) {
      RCLCPP_WARN(
        node_->get_logger(), "[动作] %s：等待 Nav2 /navigate_to_pose 动作服务器",
        name().c_str());
      server_warned_ = true;
    }
    send_time_ = node_->now();
    return false;
  }

  goal_.pose.header.stamp = node_->now();
  goal_future_ = client_->async_send_goal(goal_);
  sent_ = true;
  send_time_ = node_->now();
  return true;
}

bool NavToPoseAction::isTimeout() const
{
  return (node_->now() - send_time_).seconds() > timeout_sec_;
}

BT::NodeStatus NavToPoseAction::onRunning()
{
  if (!sent_) {
    if (node_->now() < next_send_time_) {
      return BT::NodeStatus::RUNNING;
    }
    sendGoal();
    return BT::NodeStatus::RUNNING;
  }

  if (!goal_handle_) {
    if (!goal_future_.valid()) {
      return BT::NodeStatus::FAILURE;
    }
    if (goal_future_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
      if (isTimeout()) {
        RCLCPP_WARN(node_->get_logger(), "[动作] %s：等待目标响应超时", name().c_str());
        return BT::NodeStatus::FAILURE;
      }
      return BT::NodeStatus::RUNNING;
    }

    goal_handle_ = goal_future_.get();
    if (!goal_handle_) {
      return retryOrFail("导航目标被拒绝");
    }
    RCLCPP_INFO(node_->get_logger(), "[动作] %s：目标已被 Nav2 接受", name().c_str());
    result_future_ = client_->async_get_result(goal_handle_);
    return BT::NodeStatus::RUNNING;
  }

  if (result_future_.valid() &&
    result_future_.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
  {
    const auto result = result_future_.get();
    if (result.code == rclcpp_action::ResultCode::SUCCEEDED) {
      RCLCPP_INFO(
        node_->get_logger(), "[动作] %s：到达目标 %s", name().c_str(), target_.c_str());
      return BT::NodeStatus::SUCCESS;
    }
    return retryOrFail("导航失败（code=" + std::to_string(static_cast<int>(result.code)) + "）");
  }

  if (isTimeout()) {
    client_->async_cancel_goal(goal_handle_);
    return retryOrFail("导航超时");
  }
  return BT::NodeStatus::RUNNING;
}

BT::NodeStatus NavToPoseAction::retryOrFail(const std::string & reason)
{
  ++retries_;
  goal_handle_.reset();
  sent_ = false;
  goal_future_ = std::shared_future<GoalHandle::SharedPtr>();
  result_future_ = std::shared_future<GoalHandle::WrappedResult>();

  if (retries_ > max_retries_) {
    RCLCPP_ERROR(
      node_->get_logger(), "[动作] %s：%s，重试 %d 次仍失败", name().c_str(),
      reason.c_str(), max_retries_);
    return BT::NodeStatus::FAILURE;
  }

  next_send_time_ = node_->now() + rclcpp::Duration::from_seconds(retry_delay_);
  RCLCPP_WARN(
    node_->get_logger(), "[动作] %s：%s，%.1f s 后第 %d 次重试", name().c_str(),
    reason.c_str(), retry_delay_, retries_);
  return BT::NodeStatus::RUNNING;
}

void NavToPoseAction::onHalted()
{
  if (sent_) {
    client_->async_cancel_all_goals();
    RCLCPP_WARN(
      node_->get_logger(), "[中断] %s：被更高优先级分支抢占，取消当前导航目标",
      name().c_str());
  }
}

// ---------------------------------------------------------------- 补给回血

CallSupplyHp::CallSupplyHp(
  const std::string & name, const BT::NodeConfig & config,
  rclcpp::Node::SharedPtr node, ServiceClient::SharedPtr client)
: BT::StatefulActionNode(name, config), node_(std::move(node)), client_(std::move(client))
{
}

BT::PortsList CallSupplyHp::providedPorts()
{
  return {BT::InputPort<int>("amount", 200, "请求回血量，0 表示回满")};
}

BT::NodeStatus CallSupplyHp::onStart()
{
  getInput("amount", amount_);
  start_time_ = node_->now();
  future_ = std::shared_future<std::shared_ptr<rm_referee_mock::srv::SupplyHp::Response>>();
  RCLCPP_INFO(node_->get_logger(), "[补给] 抵达补给区，调用 /supply_hp 回血");
  return BT::NodeStatus::RUNNING;
}

BT::NodeStatus CallSupplyHp::onRunning()
{
  if (!future_.valid()) {
    if (!client_->service_is_ready()) {
      RCLCPP_WARN_THROTTLE(
        node_->get_logger(), *node_->get_clock(), 2000, "[补给] 等待 /supply_hp 服务");
      return BT::NodeStatus::RUNNING;
    }
    auto request = std::make_shared<rm_referee_mock::srv::SupplyHp::Request>();
    request->amount = static_cast<uint16_t>(amount_);
    future_ = client_->async_send_request(request);
    return BT::NodeStatus::RUNNING;
  }

  if (future_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
    if ((node_->now() - start_time_).seconds() > 10.0) {
      RCLCPP_WARN(node_->get_logger(), "[补给] /supply_hp 响应超时");
      return BT::NodeStatus::FAILURE;
    }
    return BT::NodeStatus::RUNNING;
  }

  const auto response = future_.get();
  if (!response || !response->success) {
    RCLCPP_WARN(node_->get_logger(), "[补给] 回血失败");
    return BT::NodeStatus::FAILURE;
  }
  RCLCPP_INFO(node_->get_logger(), "[补给] 回血完成，当前 HP=%u", response->current_hp);
  return BT::NodeStatus::SUCCESS;
}

void CallSupplyHp::onHalted()
{
  RCLCPP_WARN(node_->get_logger(), "[中断] %s：补给流程被打断", name().c_str());
}

// ---------------------------------------------------------------- 原地待命

HoldPosition::HoldPosition(
  const std::string & name, const BT::NodeConfig & config, rclcpp::Node::SharedPtr node)
: BT::StatefulActionNode(name, config), node_(std::move(node))
{
}

BT::PortsList HoldPosition::providedPorts()
{
  return {BT::InputPort<double>("duration", 3.0, "原地待命时间（秒）")};
}

BT::NodeStatus HoldPosition::onStart()
{
  getInput("duration", duration_);
  start_time_ = node_->now();
  RCLCPP_INFO(
    node_->get_logger(), "[动作] %s：原地待命 %.1f 秒", name().c_str(), duration_);
  return BT::NodeStatus::RUNNING;
}

BT::NodeStatus HoldPosition::onRunning()
{
  if ((node_->now() - start_time_).seconds() >= duration_) {
    return BT::NodeStatus::SUCCESS;
  }
  return BT::NodeStatus::RUNNING;
}

void HoldPosition::onHalted()
{
  RCLCPP_WARN(node_->get_logger(), "[中断] %s：待命被打断", name().c_str());
}

}  // namespace rm_decision
