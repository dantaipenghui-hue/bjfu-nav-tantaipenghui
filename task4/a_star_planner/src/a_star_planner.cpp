#include "a_star_planner/a_star_planner.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace a_star_planner
{
namespace
{
constexpr double kSqrt2 = 1.4142135623730951;
constexpr double kInfinity = std::numeric_limits<double>::infinity();

struct QueueNode
{
  double f;
  double g;
  int index;
};

struct CompareQueueNode
{
  bool operator()(const QueueNode & lhs, const QueueNode & rhs) const
  {
    if (lhs.f != rhs.f) {
      return lhs.f > rhs.f;
    }
    return lhs.g < rhs.g;
  }
};
}  // namespace

bool GridMap::inBounds(int x, int y) const
{
  return x >= 0 && x < width && y >= 0 && y < height;
}

bool GridMap::isFree(int x, int y) const
{
  if (!inBounds(x, y)) {
    return false;
  }
  return data[static_cast<std::size_t>(index(x, y))] == 0;
}

AStarPlanner::AStarPlanner(const GridMap & map)
: map_(map)
{
}

double AStarPlanner::heuristic(int dx, int dy, Heuristic heuristic_type) const
{
  const double adx = std::abs(dx);
  const double ady = std::abs(dy);
  switch (heuristic_type) {
    case Heuristic::Manhattan:
      return adx + ady;
    case Heuristic::Euclidean:
      return std::sqrt(adx * adx + ady * ady);
    case Heuristic::Dijkstra:
    default:
      return 0.0;
  }
}

PlanResult AStarPlanner::plan(
  const std::pair<int, int> & start,
  const std::pair<int, int> & goal,
  Heuristic heuristic_type) const
{
  PlanResult result;
  const auto begin = std::chrono::steady_clock::now();

  if (!map_.isFree(start.first, start.second) || !map_.isFree(goal.first, goal.second)) {
    return result;
  }

  const int total = map_.width * map_.height;
  const int start_index = map_.index(start.first, start.second);
  const int goal_index = map_.index(goal.first, goal.second);

  std::vector<double> g_score(static_cast<std::size_t>(total), kInfinity);
  std::vector<int> parent(static_cast<std::size_t>(total), -1);
  std::vector<uint8_t> closed(static_cast<std::size_t>(total), 0);

  std::priority_queue<QueueNode, std::vector<QueueNode>, CompareQueueNode> open;

  g_score[static_cast<std::size_t>(start_index)] = 0.0;
  open.push({heuristic(start.first - goal.first, start.second - goal.second, heuristic_type),
    0.0, start_index});

  const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
  const int dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

  while (!open.empty()) {
    const QueueNode current = open.top();
    open.pop();

    if (closed[static_cast<std::size_t>(current.index)] != 0U) {
      continue;
    }
    closed[static_cast<std::size_t>(current.index)] = 1;
    ++result.expanded_nodes;

    if (current.index == goal_index) {
      break;
    }

    const int cx = current.index % map_.width;
    const int cy = current.index / map_.width;

    for (int i = 0; i < 8; ++i) {
      const int nx = cx + dx[i];
      const int ny = cy + dy[i];
      if (!map_.isFree(nx, ny)) {
        continue;
      }

      const bool diagonal = dx[i] != 0 && dy[i] != 0;
      if (diagonal && (!map_.isFree(cx + dx[i], cy) || !map_.isFree(cx, cy + dy[i]))) {
        continue;  // 禁止贴着障碍物斜穿
      }

      const int neighbor = map_.index(nx, ny);
      if (closed[static_cast<std::size_t>(neighbor)] != 0U) {
        continue;
      }

      const double step = diagonal ? kSqrt2 : 1.0;
      const double tentative_g = g_score[static_cast<std::size_t>(current.index)] + step;
      if (tentative_g < g_score[static_cast<std::size_t>(neighbor)]) {
        g_score[static_cast<std::size_t>(neighbor)] = tentative_g;
        parent[static_cast<std::size_t>(neighbor)] = current.index;
        const double h = heuristic(nx - goal.first, ny - goal.second, heuristic_type);
        open.push({tentative_g + h, tentative_g, neighbor});
      }
    }
  }

  const double goal_g = g_score[static_cast<std::size_t>(goal_index)];
  if (!std::isfinite(goal_g)) {
    result.elapsed_ms = std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - begin).count();
    return result;
  }

  result.success = true;
  result.path_cost = goal_g * map_.resolution;

  int cursor = goal_index;
  while (cursor != -1) {
    result.path.emplace_back(cursor % map_.width, cursor / map_.width);
    if (cursor == start_index) {
      break;
    }
    cursor = parent[static_cast<std::size_t>(cursor)];
  }
  std::reverse(result.path.begin(), result.path.end());

  result.elapsed_ms = std::chrono::duration<double, std::milli>(
    std::chrono::steady_clock::now() - begin).count();
  return result;
}

}  // namespace a_star_planner
