#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

#include "a_star_planner/a_star_planner.hpp"
#include "a_star_planner/map_io.hpp"

namespace
{

void printUsage(const char * program)
{
  std::printf(
    "用法: %s <map.pgm> <start_x> <start_y> <goal_x> <goal_y> [输出目录]\n"
    "  坐标为栅格像素坐标，x 为列、y 为行，原点在左上角。\n", program);
}

bool writePathCsv(
  const std::string & path,
  const std::vector<std::pair<int, int>> & points)
{
  std::ofstream stream(path);
  if (!stream) {
    return false;
  }
  stream << "x,y\n";
  for (const auto & point : points) {
    stream << point.first << ',' << point.second << '\n';
  }
  return true;
}

}  // namespace

int main(int argc, char ** argv)
{
  if (argc < 6) {
    printUsage(argv[0]);
    return 1;
  }

  const std::string map_path = argv[1];
  const int start_x = std::stoi(argv[2]);
  const int start_y = std::stoi(argv[3]);
  const int goal_x = std::stoi(argv[4]);
  const int goal_y = std::stoi(argv[5]);
  const std::string output_dir = argc > 6 ? argv[6] : "";

  a_star_planner::GridMap map;
  std::string error;
  if (!a_star_planner::loadPgmMap(map_path, 0.05, 0.0, 0.0, map, error)) {
    std::printf("加载地图失败: %s\n", error.c_str());
    return 1;
  }

  std::printf("地图: %dx%d, 分辨率 %.3f m/px\n", map.width, map.height, map.resolution);
  std::printf("起点: (%d, %d)  终点: (%d, %d)\n\n", start_x, start_y, goal_x, goal_y);

  const a_star_planner::AStarPlanner planner(map);
  const std::pair<a_star_planner::AStarPlanner::Heuristic, std::string> cases[] = {
    {a_star_planner::AStarPlanner::Heuristic::Dijkstra, "dijkstra"},
    {a_star_planner::AStarPlanner::Heuristic::Manhattan, "manhattan"},
    {a_star_planner::AStarPlanner::Heuristic::Euclidean, "euclidean"},
  };

  std::printf("%-12s %-6s %-10s %-12s %-10s\n",
    "启发函数", "成功", "扩展节点", "路径代价(m)", "耗时(ms)");

  std::ofstream stats_stream;
  if (!output_dir.empty()) {
    stats_stream.open(output_dir + "/stats.csv");
    stats_stream << "heuristic,success,expanded_nodes,path_cost_m,elapsed_ms\n";
  }

  bool all_success = true;
  for (const auto & item : cases) {
    const auto result = planner.plan(
      {start_x, start_y}, {goal_x, goal_y}, item.first);
    std::printf("%-12s %-6s %-10d %-12.3f %-10.2f\n",
      item.second.c_str(),
      result.success ? "是" : "否",
      result.expanded_nodes,
      result.path_cost,
      result.elapsed_ms);

    all_success = all_success && result.success;

    if (stats_stream) {
      stats_stream << item.second << ',' << (result.success ? 1 : 0) << ','
                   << result.expanded_nodes << ',' << result.path_cost << ','
                   << result.elapsed_ms << '\n';
    }

    if (!output_dir.empty() && result.success) {
      const std::string csv_path = output_dir + "/path_" + item.second + ".csv";
      if (!writePathCsv(csv_path, result.path)) {
        std::printf("写入 %s 失败\n", csv_path.c_str());
        return 1;
      }
    }
  }

  if (!all_success) {
    std::printf("\n存在规划失败，请检查起点/终点是否落在障碍或未知区域。\n");
    return 2;
  }

  if (!output_dir.empty()) {
    std::printf("\n路径已写入 %s/path_*.csv\n", output_dir.c_str());
  }
  return 0;
}
