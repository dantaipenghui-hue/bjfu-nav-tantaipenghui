#ifndef RM_DECISION__BT_NODES_HPP_
#define RM_DECISION__BT_NODES_HPP_

#include <chrono>
#include <future>
#include <memory>
#include <string>

#include "behaviortree_cpp/action_node.h"
#include "behaviortree_cpp/bt_factory.h"
#include "behaviortree_cpp/condition_node.h"
#include "nav2_msgs/action/navigate_to_pose.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include "rm_decision/referee_state.hpp"
#include "rm_referee_mock/srv/supply_hp.hpp"

namespace rm_decision
{

/// 把最新裁判数据写进黑板（hp / ammo / game_started），等价于订阅裁判话题的桥接节点
class RefereeStateSync : public BT::SyncActionNode
{
public:
  RefereeStateSync(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node, std::shared_ptr<RefereeState> state);

  static BT::PortsList providedPorts() { return {}; }
  BT::NodeStatus tick() override;

private:
  rclcpp::Node::SharedPtr node_;
  std::shared_ptr<RefereeState> state_;
  RefereeSnapshot last_;
  bool has_last_{false};
};

class IsGameStarted : public BT::ConditionNode
{
public:
  IsGameStarted(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node);

  static BT::PortsList providedPorts() { return {}; }
  BT::NodeStatus tick() override;

private:
  rclcpp::Node::SharedPtr node_;
  bool last_{false};
  bool has_last_{false};
};

class IsHpLow : public BT::ConditionNode
{
public:
  IsHpLow(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node);

  static BT::PortsList providedPorts();
  BT::NodeStatus tick() override;

private:
  rclcpp::Node::SharedPtr node_;
  bool last_{false};
  bool has_last_{false};
};

class HasEnoughAmmo : public BT::ConditionNode
{
public:
  HasEnoughAmmo(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node);

  static BT::PortsList providedPorts();
  BT::NodeStatus tick() override;

private:
  rclcpp::Node::SharedPtr node_;
  bool last_{true};
  bool has_last_{false};
};

/// 异步导航动作：向 Nav2 发送 NavigateToPose 目标，RUNNING 期间持续轮询结果，
/// 被更高优先级分支抢占时取消当前目标。
class NavToPoseAction : public BT::StatefulActionNode
{
public:
  using ActionClient = rclcpp_action::Client<nav2_msgs::action::NavigateToPose>;
  using GoalHandle = rclcpp_action::ClientGoalHandle<nav2_msgs::action::NavigateToPose>;

  NavToPoseAction(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node, ActionClient::SharedPtr client);

  static BT::PortsList providedPorts();

  BT::NodeStatus onStart() override;
  BT::NodeStatus onRunning() override;
  void onHalted() override;

private:
  bool sendGoal();
  bool isTimeout() const;
  BT::NodeStatus retryOrFail(const std::string & reason);

  rclcpp::Node::SharedPtr node_;
  ActionClient::SharedPtr client_;
  nav2_msgs::action::NavigateToPose::Goal goal_;
  std::string target_;
  double timeout_sec_{120.0};
  rclcpp::Time send_time_;
  bool sent_{false};
  bool server_warned_{false};
  int retries_{0};
  int max_retries_{5};
  double retry_delay_{1.5};
  rclcpp::Time next_send_time_;
  GoalHandle::SharedPtr goal_handle_;
  std::shared_future<GoalHandle::SharedPtr> goal_future_;
  std::shared_future<GoalHandle::WrappedResult> result_future_;
};

/// 调用 /supply_hp 服务回血（异步等待结果）
class CallSupplyHp : public BT::StatefulActionNode
{
public:
  using ServiceClient = rclcpp::Client<rm_referee_mock::srv::SupplyHp>;

  CallSupplyHp(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node, ServiceClient::SharedPtr client);

  static BT::PortsList providedPorts();

  BT::NodeStatus onStart() override;
  BT::NodeStatus onRunning() override;
  void onHalted() override;

private:
  rclcpp::Node::SharedPtr node_;
  ServiceClient::SharedPtr client_;
  int amount_{0};
  std::shared_future<std::shared_ptr<rm_referee_mock::srv::SupplyHp::Response>> future_;
  rclcpp::Time start_time_;
};

/// 原地待命：到达目标后保持若干秒，避免对同一目标反复下发导航请求
class HoldPosition : public BT::StatefulActionNode
{
public:
  HoldPosition(
    const std::string & name, const BT::NodeConfig & config,
    rclcpp::Node::SharedPtr node);

  static BT::PortsList providedPorts();

  BT::NodeStatus onStart() override;
  BT::NodeStatus onRunning() override;
  void onHalted() override;

private:
  rclcpp::Node::SharedPtr node_;
  double duration_{3.0};
  rclcpp::Time start_time_;
};

}  // namespace rm_decision

#endif  // RM_DECISION__BT_NODES_HPP_
