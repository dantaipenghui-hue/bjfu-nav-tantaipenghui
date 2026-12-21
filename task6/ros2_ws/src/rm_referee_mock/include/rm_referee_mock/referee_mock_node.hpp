#ifndef RM_REFEREE_MOCK__REFEREE_MOCK_NODE_HPP_
#define RM_REFEREE_MOCK__REFEREE_MOCK_NODE_HPP_

#include <chrono>
#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "rm_referee_mock/msg/robot_status.hpp"
#include "rm_referee_mock/srv/supply_hp.hpp"

namespace rm_referee_mock
{

/// 裁判系统模拟节点：以固定频率发布比赛阶段 / 血量 / 弹量，
/// 并提供 /supply_hp 回血服务（补给区调用）。
class RefereeMockNode : public rclcpp::Node
{
public:
  explicit RefereeMockNode(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());

private:
  void onTimer();
  void handleSupplyHp(
    const std::shared_ptr<rm_referee_mock::srv::SupplyHp::Request> request,
    std::shared_ptr<rm_referee_mock::srv::SupplyHp::Response> response);

  rclcpp::Publisher<rm_referee_mock::msg::RobotStatus>::SharedPtr status_pub_;
  rclcpp::Service<rm_referee_mock::srv::SupplyHp>::SharedPtr supply_srv_;
  rclcpp::TimerBase::SharedPtr timer_;

  uint8_t robot_id_{1};
  int max_hp_{200};
  int current_hp_{200};
  int current_ammo_{300};
  int game_progress_{0};

  double auto_start_sec_{3.0};
  double ambush_sec_{12.0};
  int ambush_hp_{25};
  bool auto_started_{false};
  bool ambush_done_{false};

  std::chrono::steady_clock::time_point start_time_;
};

}  // namespace rm_referee_mock

#endif  // RM_REFEREE_MOCK__REFEREE_MOCK_NODE_HPP_
