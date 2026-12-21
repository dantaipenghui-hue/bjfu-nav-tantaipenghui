#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "rm_decision/sentry_decision_node.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<rm_decision::SentryDecisionNode>();
  node->initialize();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
