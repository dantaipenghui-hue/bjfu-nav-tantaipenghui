#include "rm_referee_mock/referee_mock_node.hpp"

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>

using namespace std::chrono_literals;

namespace rm_referee_mock
{

RefereeMockNode::RefereeMockNode(const rclcpp::NodeOptions & options)
: Node("referee_mock_node", options)
{
  max_hp_ = declare_parameter<int>("max_hp", 200);
  current_hp_ = declare_parameter<int>("initial_hp", max_hp_);
  current_ammo_ = declare_parameter<int>("initial_ammo", 300);
  auto_start_sec_ = declare_parameter<double>("auto_start_sec", 3.0);
  ambush_sec_ = declare_parameter<double>("ambush_sec", 12.0);
  ambush_hp_ = declare_parameter<int>("ambush_hp", 25);
  robot_id_ = static_cast<uint8_t>(declare_parameter<int>("robot_id", 7));

  status_pub_ = create_publisher<rm_referee_mock::msg::RobotStatus>(
    "/referee/robot_status", rclcpp::QoS(10));
  supply_srv_ = create_service<rm_referee_mock::srv::SupplyHp>(
    "/supply_hp",
    std::bind(
      &RefereeMockNode::handleSupplyHp, this,
      std::placeholders::_1, std::placeholders::_2));

  timer_ = create_wall_timer(100ms, std::bind(&RefereeMockNode::onTimer, this));
  start_time_ = std::chrono::steady_clock::now();

  RCLCPP_INFO(
    get_logger(),
    "裁判模拟启动：HP %d/%d，弹量 %d；%.1f s 后自动开赛，开赛后 %.1f s 注入低血量 %d",
    current_hp_, max_hp_, current_ammo_, auto_start_sec_, ambush_sec_, ambush_hp_);
}

void RefereeMockNode::onTimer()
{
  const double elapsed = std::chrono::duration<double>(
    std::chrono::steady_clock::now() - start_time_).count();

  if (!auto_started_ && auto_start_sec_ > 0.0 && elapsed >= auto_start_sec_) {
    auto_started_ = true;
    game_progress_ = 4;
    RCLCPP_INFO(get_logger(), "比赛开始（game_progress=4），哨兵开始自主决策");
  }

  if (auto_started_ && !ambush_done_ && ambush_sec_ > 0.0 &&
    elapsed >= auto_start_sec_ + ambush_sec_)
  {
    ambush_done_ = true;
    const int before = current_hp_;
    current_hp_ = std::min(current_hp_, ambush_hp_);
    RCLCPP_WARN(
      get_logger(), "哨兵在前往中心点途中被命中：HP %d -> %d（触发低血回防）",
      before, current_hp_);
  }

  rm_referee_mock::msg::RobotStatus status;
  status.header.stamp = now();
  status.header.frame_id = "referee";
  status.robot_id = robot_id_;
  status.game_progress = game_progress_;
  status.current_hp = static_cast<uint16_t>(current_hp_);
  status.max_hp = static_cast<uint16_t>(max_hp_);
  status.remaining_ammo = static_cast<uint16_t>(current_ammo_);
  status_pub_->publish(status);
}

void RefereeMockNode::handleSupplyHp(
  const std::shared_ptr<rm_referee_mock::srv::SupplyHp::Request> request,
  std::shared_ptr<rm_referee_mock::srv::SupplyHp::Response> response)
{
  const int before = current_hp_;
  const int amount = request->amount > 0 ? request->amount : max_hp_;
  current_hp_ = std::min(max_hp_, current_hp_ + amount);

  response->success = true;
  response->current_hp = static_cast<uint16_t>(current_hp_);
  response->message = "补给区回血成功";

  RCLCPP_INFO(
    get_logger(), "/supply_hp 请求 %d 点：HP %d -> %d", amount, before, current_hp_);
}

}  // namespace rm_referee_mock
