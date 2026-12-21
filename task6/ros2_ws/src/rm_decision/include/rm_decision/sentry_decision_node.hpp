#ifndef RM_DECISION__SENTRY_DECISION_NODE_HPP_
#define RM_DECISION__SENTRY_DECISION_NODE_HPP_

#include <memory>
#include <string>

#include "behaviortree_cpp/bt_factory.h"
#include "nav2_msgs/action/navigate_to_pose.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp_action/rclcpp_action.hpp"
#include "rm_decision/referee_state.hpp"
#include "rm_referee_mock/msg/robot_status.hpp"
#include "rm_referee_mock/srv/supply_hp.hpp"
#include "std_msgs/msg/string.hpp"

namespace rm_decision
{

/// 哨兵决策节点：订阅裁判状态话题写入黑板，按固定频率 tick 行为树，
/// 树中的导航动作直接调用 Nav2 /navigate_to_pose，补给动作调用 /supply_hp。
class SentryDecisionNode : public rclcpp::Node
{
public:
  using NavClient = rclcpp_action::Client<nav2_msgs::action::NavigateToPose>;
  using SupplyClient = rclcpp::Client<rm_referee_mock::srv::SupplyHp>;

  explicit SentryDecisionNode(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());
  ~SentryDecisionNode() override;

  /// 需要在 shared_from_this() 可用后调用：注册 BT 节点并加载 XML
  void initialize();

private:
  void onRefereeStatus(const rm_referee_mock::msg::RobotStatus::SharedPtr msg);
  void onTick();
  void publishActiveAction();
  std::string resolveTreeFile();

  std::shared_ptr<RefereeState> state_;
  BT::BehaviorTreeFactory factory_;
  std::unique_ptr<BT::Tree> tree_;

  rclcpp::Subscription<rm_referee_mock::msg::RobotStatus>::SharedPtr status_sub_;
  NavClient::SharedPtr nav_client_;
  SupplyClient::SharedPtr supply_client_;
  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr active_pub_;
  rclcpp::TimerBase::SharedPtr tick_timer_;

  std::string last_active_;
  int tick_ms_{50};
};

}  // namespace rm_decision

#endif  // RM_DECISION__SENTRY_DECISION_NODE_HPP_
