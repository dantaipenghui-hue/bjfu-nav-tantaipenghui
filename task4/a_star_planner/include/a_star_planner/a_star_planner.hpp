#ifndef A_STAR_PLANNER__A_STAR_PLANNER_HPP_
#define A_STAR_PLANNER__A_STAR_PLANNER_HPP_

#include <cstdint>
#include <utility>
#include <vector>

namespace a_star_planner
{

/// 二维栅格地图：0 空闲，100 占据，-1 未知。
struct GridMap
{
  int width{0};
  int height{0};
  double resolution{0.05};
  double origin_x{0.0};
  double origin_y{0.0};
  std::vector<int8_t> data;

  bool inBounds(int x, int y) const;
  bool isFree(int x, int y) const;
  int index(int x, int y) const {return y * width + x;}
};

/// A* 规划结果与统计信息。
struct PlanResult
{
  bool success{false};
  std::vector<std::pair<int, int>> path;  // 栅格坐标 (x=列, y=行)
  int expanded_nodes{0};
  double path_cost{0.0};   // 米
  double elapsed_ms{0.0};
};

/// 二维栅格 A* 规划器，支持三种启发函数对比。
class AStarPlanner
{
public:
  enum class Heuristic
  {
    Dijkstra,   // h(n) = 0
    Manhattan,  // h(n) = |dx| + |dy|
    Euclidean,  // h(n) = sqrt(dx^2 + dy^2)
  };

  explicit AStarPlanner(const GridMap & map);

  PlanResult plan(
    const std::pair<int, int> & start,
    const std::pair<int, int> & goal,
    Heuristic heuristic_type) const;

private:
  double heuristic(int dx, int dy, Heuristic heuristic_type) const;

  const GridMap & map_;
};

}  // namespace a_star_planner

#endif  // A_STAR_PLANNER__A_STAR_PLANNER_HPP_
