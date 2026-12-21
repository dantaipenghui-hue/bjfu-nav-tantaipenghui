#include "rm_decision/sentry_decision_node.hpp"

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "ament_index_cpp/get_package_share_directory.hpp"
#include "rm_decision/bt_nodes.hpp"

namespace rm_decision
{

SentryDecisionNode::SentryDecisionNode(const rclcpp::NodeOptions & options)
: Node("sentry_decision_node", options), state_(std::make_shared<RefereeState>())
{
  tick_ms_ = declare_parameter<int>("tick_ms", 50);

  nav_client_ = rclcpp_action::create_client<nav2_msgs::action::NavigateToPose>(
    this, "/navigate_to_pose");
  supply_client_ = create_client<rm_referee_mock::srv::SupplyHp>("/supply_hp");

  status_sub_ = create_subscription<rm_referee_mock::msg::RobotStatus>(
    "/referee/robot_status", rclcpp::QoS(10),
    std::bind(&SentryDecisionNode::onRefereeStatus, this, std::placeholders::_1));
  active_pub_ = create_publisher<std_msgs::msg::String>("/decision/active_action", 10);

  RCLCPP_INFO(get_logger(), "哨兵决策节点启动，tick 周期 %d ms", tick_ms_);
}

SentryDecisionNode::~SentryDecisionNode()
{
  if (tree_) {
    tree_->haltTree();
  }
}

void SentryDecisionNode::initialize()
{
  auto self = shared_from_this();

  factory_.registerBuilder<RefereeStateSync>(
    "RefereeStateSync",
    [self, this](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<RefereeStateSync>(name, config, self, state_);
    });
  factory_.registerBuilder<IsGameStarted>(
    "IsGameStarted",
    [self](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<IsGameStarted>(name, config, self);
    });
  factory_.registerBuilder<IsHpLow>(
    "IsHpLow",
    [self](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<IsHpLow>(name, config, self);
    });
  factory_.registerBuilder<HasEnoughAmmo>(
    "HasEnoughAmmo",
    [self](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<HasEnoughAmmo>(name, config, self);
    });
  factory_.registerBuilder<NavToPoseAction>(
    "NavToPoseAction",
    [self, this](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<NavToPoseAction>(name, config, self, nav_client_);
    });
  factory_.registerBuilder<CallSupplyHp>(
    "CallSupplyHp",
    [self, this](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<CallSupplyHp>(name, config, self, supply_client_);
    });
  factory_.registerBuilder<HoldPosition>(
    "HoldPosition",
    [self](const std::string & name, const BT::NodeConfig & config) {
      return std::make_unique<HoldPosition>(name, config, self);
    });

  const std::string tree_file = resolveTreeFile();
  RCLCPP_INFO(get_logger(), "加载行为树：%s", tree_file.c_str());
  tree_ = std::make_unique<BT::Tree>(factory_.createTreeFromFile(tree_file));

  auto blackboard = tree_->rootBlackboard();
  blackboard->set("hp", 200);
  blackboard->set("ammo", 300);
  blackboard->set("game_started", false);

  tick_timer_ = create_wall_timer(
    std::chrono::milliseconds(tick_ms_), std::bind(&SentryDecisionNode::onTick, this));
}

std::string SentryDecisionNode::resolveTreeFile()
{
  const std::string param = declare_parameter<std::string>("tree_file", "");
  if (!param.empty()) {
    return param;
  }
  return ament_index_cpp::get_package_share_directory("rm_decision") +
         "/config/sentry_decision.xml";
}

void SentryDecisionNode::onRefereeStatus(
  const rm_referee_mock::msg::RobotStatus::SharedPtr msg)
{
  RefereeSnapshot snapshot;
  snapshot.hp = static_cast<int>(msg->current_hp);
  snapshot.max_hp = static_cast<int>(msg->max_hp);
  snapshot.ammo = static_cast<int>(msg->remaining_ammo);
  // 对齐 RM 裁判系统：game_progress >= 4 表示比赛进行中
  snapshot.game_started = msg->game_progress >= 4;
  state_->update(snapshot);
}

void SentryDecisionNode::onTick()
{
  if (!tree_) {
    return;
  }
  tree_->tickOnce();
  publishActiveAction();
}

void SentryDecisionNode::publishActiveAction()
{
  std::vector<std::string> names;
  for (const auto & subtree : tree_->subtrees) {
    for (const auto & node : subtree->nodes) {
      if (node->type() == BT::NodeType::ACTION && node->status() == BT::NodeStatus::RUNNING) {
        names.push_back(node->name());
      }
    }
  }

  std::string joined;
  for (size_t i = 0; i < names.size(); ++i) {
    joined += (i ? " + " : "") + names[i];
  }
  if (joined.empty()) {
    joined = "（无）";
  }
  if (joined == last_active_) {
    return;
  }

  last_active_ = joined;
  std_msgs::msg::String msg;
  msg.data = joined;
  active_pub_->publish(msg);
  RCLCPP_INFO(get_logger(), "[决策] 当前执行节点：%s", joined.c_str());
}

}  // namespace rm_decision
