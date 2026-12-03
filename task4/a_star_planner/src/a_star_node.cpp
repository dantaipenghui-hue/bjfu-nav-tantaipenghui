#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "a_star_planner/a_star_planner.hpp"
#include "a_star_planner/map_io.hpp"
#include "geometry_msgs/msg/pose_stamped.hpp"
#include "nav_msgs/msg/occupancy_grid.hpp"
#include "nav_msgs/msg/path.hpp"
#include "rclcpp/rclcpp.hpp"
#include "visualization_msgs/msg/marker_array.hpp"

namespace
{

struct PlanSpec
{
  a_star_planner::AStarPlanner::Heuristic heuristic;
  std::string name;
};

}  // namespace

class AStarNode : public rclcpp::Node
{
public:
  AStarNode()
  : Node("a_star_node")
  {
    map_pgm_ = declare_parameter<std::string>("map_pgm", "");
    resolution_ = declare_parameter<double>("resolution", 0.05);
    origin_x_ = declare_parameter<double>("origin_x", 0.0);
    origin_y_ = declare_parameter<double>("origin_y", 0.0);
    start_x_ = declare_parameter<int>("start_x", 20);
    start_y_ = declare_parameter<int>("start_y", 20);
    goal_x_ = declare_parameter<int>("goal_x", 200);
    goal_y_ = declare_parameter<int>("goal_y", 150);

    std::string error;
    if (!a_star_planner::loadPgmMap(map_pgm_, resolution_, origin_x_, origin_y_, map_, error)) {
      RCLCPP_ERROR(get_logger(), "加载地图失败: %s", error.c_str());
      throw std::runtime_error(error);
    }

    planner_ = std::make_unique<a_star_planner::AStarPlanner>(map_);

    const auto transient_qos = rclcpp::QoS(1).transient_local().reliable();
    map_pub_ = create_publisher<nav_msgs::msg::OccupancyGrid>(
      "a_star/map", transient_qos);
    path_pubs_[0] = create_publisher<nav_msgs::msg::Path>("a_star/path_dijkstra", 10);
    path_pubs_[1] = create_publisher<nav_msgs::msg::Path>("a_star/path_manhattan", 10);
    path_pubs_[2] = create_publisher<nav_msgs::msg::Path>("a_star/path_euclidean", 10);
    marker_pub_ = create_publisher<visualization_msgs::msg::MarkerArray>(
      "a_star/markers", 10);

    timer_ = create_wall_timer(
      std::chrono::seconds(2), std::bind(&AStarNode::publishAll, this));

    publishAll();
    RCLCPP_INFO(
      get_logger(), "A* 节点已启动: 地图 %dx%d, 起点 (%d,%d), 终点 (%d,%d)",
      map_.width, map_.height, start_x_, start_y_, goal_x_, goal_y_);
  }

private:
  void publishAll()
  {
    publishMap();

    const PlanSpec specs[3] = {
      {a_star_planner::AStarPlanner::Heuristic::Dijkstra, "dijkstra"},
      {a_star_planner::AStarPlanner::Heuristic::Manhattan, "manhattan"},
      {a_star_planner::AStarPlanner::Heuristic::Euclidean, "euclidean"},
    };

    visualization_msgs::msg::MarkerArray markers;
    int marker_id = 0;

    for (std::size_t i = 0; i < 3; ++i) {
      const auto result = planner_->plan(
        {start_x_, start_y_}, {goal_x_, goal_y_}, specs[i].heuristic);

      nav_msgs::msg::Path path;
      path.header.stamp = now();
      path.header.frame_id = "map";

      visualization_msgs::msg::Marker line;
      line.header = path.header;
      line.ns = "a_star_paths";
      line.id = marker_id++;
      line.type = visualization_msgs::msg::Marker::LINE_STRIP;
      line.action = visualization_msgs::msg::Marker::ADD;
      line.scale.x = 0.045;
      line.pose.orientation.w = 1.0;
      line.lifetime = rclcpp::Duration::from_seconds(0.0);

      const float colors[3][3] = {
        {0.95F, 0.25F, 0.20F},
        {0.10F, 0.90F, 0.25F},
        {0.25F, 0.55F, 1.00F},
      };
      line.color.r = colors[i][0];
      line.color.g = colors[i][1];
      line.color.b = colors[i][2];
      line.color.a = 0.95F;

      for (const auto & cell : result.path) {
        geometry_msgs::msg::PoseStamped pose;
        pose.header = path.header;
        pose.pose.position.x = origin_x_ + (cell.first + 0.5) * resolution_;
        pose.pose.position.y = origin_y_ + (map_.height - 1 - cell.second + 0.5) * resolution_;
        pose.pose.orientation.w = 1.0;
        path.poses.push_back(pose);
        line.points.push_back(pose.pose.position);
      }

      path_pubs_[i]->publish(path);
      markers.markers.push_back(line);

      RCLCPP_INFO(
        get_logger(), "%s: 成功=%s 扩展=%d 代价=%.3f m 耗时=%.2f ms",
        specs[i].name.c_str(), result.success ? "true" : "false",
        result.expanded_nodes, result.path_cost, result.elapsed_ms);
    }

    markers.markers.push_back(makeSphereMarker("start", 10, start_x_, start_y_, 0.0F, 1.0F, 0.2F));
    markers.markers.push_back(makeSphereMarker("goal", 11, goal_x_, goal_y_, 1.0F, 0.9F, 0.1F));
    marker_pub_->publish(markers);
  }

  visualization_msgs::msg::Marker makeSphereMarker(
    const std::string & ns, int id, int cell_x, int cell_y,
    float r, float g, float b)
  {
    visualization_msgs::msg::Marker marker;
    marker.header.frame_id = "map";
    marker.header.stamp = now();
    marker.ns = ns;
    marker.id = id;
    marker.type = visualization_msgs::msg::Marker::SPHERE;
    marker.action = visualization_msgs::msg::Marker::ADD;
    marker.pose.position.x = origin_x_ + (cell_x + 0.5) * resolution_;
    marker.pose.position.y = origin_y_ + (map_.height - 1 - cell_y + 0.5) * resolution_;
    marker.pose.position.z = 0.25;
    marker.pose.orientation.w = 1.0;
    marker.scale.x = 0.35;
    marker.scale.y = 0.35;
    marker.scale.z = 0.35;
    marker.color.r = r;
    marker.color.g = g;
    marker.color.b = b;
    marker.color.a = 0.9F;
    return marker;
  }

  void publishMap()
  {
    nav_msgs::msg::OccupancyGrid grid;
    grid.header.stamp = now();
    grid.header.frame_id = "map";
    grid.info.resolution = resolution_;
    grid.info.width = static_cast<uint32_t>(map_.width);
    grid.info.height = static_cast<uint32_t>(map_.height);
    grid.info.origin.position.x = origin_x_;
    grid.info.origin.position.y = origin_y_;
    grid.info.origin.orientation.w = 1.0;

    grid.data.resize(static_cast<std::size_t>(map_.width) * map_.height);
    for (int row = 0; row < map_.height; ++row) {
      for (int col = 0; col < map_.width; ++col) {
        const int source = row * map_.width + col;
        const int target = (map_.height - 1 - row) * map_.width + col;
        grid.data[static_cast<std::size_t>(target)] = map_.data[static_cast<std::size_t>(source)];
      }
    }

    map_pub_->publish(grid);
  }

  std::string map_pgm_;
  double resolution_{0.05};
  double origin_x_{0.0};
  double origin_y_{0.0};
  int start_x_{20};
  int start_y_{20};
  int goal_x_{200};
  int goal_y_{150};

  a_star_planner::GridMap map_;
  std::unique_ptr<a_star_planner::AStarPlanner> planner_;

  rclcpp::Publisher<nav_msgs::msg::OccupancyGrid>::SharedPtr map_pub_;
  rclcpp::Publisher<nav_msgs::msg::Path>::SharedPtr path_pubs_[3];
  rclcpp::Publisher<visualization_msgs::msg::MarkerArray>::SharedPtr marker_pub_;
  rclcpp::TimerBase::SharedPtr timer_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  try {
    auto node = std::make_shared<AStarNode>();
    rclcpp::spin(node);
  } catch (const std::exception & exception) {
    fprintf(stderr, "A* 节点启动失败: %s\n", exception.what());
    rclcpp::shutdown();
    return 1;
  }
  rclcpp::shutdown();
  return 0;
}
