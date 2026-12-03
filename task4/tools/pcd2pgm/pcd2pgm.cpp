// 将 Point-LIO / FAST-LIO 保存的 PCD 点云投影为 Nav2 可用的二维栅格地图。
// 用法: pcd2pgm <input.pcd> <output_prefix> [resolution] [obstacle_min_height] [obstacle_max_height]
// 输出: <output_prefix>.pgm 与 <output_prefix>.yaml

#include <pcl/io/pcd_io.h>
#include <pcl/point_types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace
{

struct Options
{
  std::string input;
  std::string output_prefix;
  double resolution{0.05};
  double obstacle_min_height{0.15};
  double obstacle_max_height{1.50};
};

void printUsage(const char * program)
{
  std::printf(
    "用法: %s <input.pcd> <output_prefix> [resolution=0.05] "
    "[obstacle_min_height=0.15] [obstacle_max_height=1.50]\n", program);
}

// 用 z 方向直方图的峰值估计地面高度，避免把地面点当成障碍。
double estimateGroundZ(const pcl::PointCloud<pcl::PointXYZ> & cloud)
{
  float min_z = std::numeric_limits<float>::max();
  float max_z = std::numeric_limits<float>::lowest();
  for (const auto & point : cloud) {
    if (!std::isfinite(point.z)) {
      continue;
    }
    min_z = std::min(min_z, point.z);
    max_z = std::max(max_z, point.z);
  }
  if (min_z > max_z) {
    return 0.0;
  }

  constexpr int kBinCount = 200;
  const double span = std::max(1e-3, static_cast<double>(max_z - min_z));
  std::vector<int> histogram(kBinCount, 0);
  for (const auto & point : cloud) {
    if (!std::isfinite(point.z)) {
      continue;
    }
    const int bin = std::clamp(
      static_cast<int>((point.z - min_z) / span * (kBinCount - 1)), 0, kBinCount - 1);
    ++histogram[static_cast<std::size_t>(bin)];
  }
  const int peak = static_cast<int>(
    std::max_element(histogram.begin(), histogram.end()) - histogram.begin());
  return min_z + (peak + 0.5) * span / kBinCount;
}

}  // namespace

int main(int argc, char ** argv)
{
  if (argc < 3) {
    printUsage(argv[0]);
    return 1;
  }

  Options options;
  options.input = argv[1];
  options.output_prefix = argv[2];
  if (argc > 3) {
    options.resolution = std::stod(argv[3]);
  }
  if (argc > 4) {
    options.obstacle_min_height = std::stod(argv[4]);
  }
  if (argc > 5) {
    options.obstacle_max_height = std::stod(argv[5]);
  }

  pcl::PointCloud<pcl::PointXYZ> cloud;
  if (pcl::io::loadPCDFile<pcl::PointXYZ>(options.input, cloud) != 0) {
    std::printf("读取点云失败: %s\n", options.input.c_str());
    return 1;
  }
  if (cloud.empty()) {
    std::printf("点云为空: %s\n", options.input.c_str());
    return 1;
  }

  const double ground_z = estimateGroundZ(cloud);
  const double obstacle_low = ground_z + options.obstacle_min_height;
  const double obstacle_high = ground_z + options.obstacle_max_height;

  double min_x = std::numeric_limits<double>::max();
  double max_x = std::numeric_limits<double>::lowest();
  double min_y = std::numeric_limits<double>::max();
  double max_y = std::numeric_limits<double>::lowest();
  for (const auto & point : cloud) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y) ||
      point.z < obstacle_low || point.z > obstacle_high)
    {
      continue;
    }
    min_x = std::min(min_x, static_cast<double>(point.x));
    max_x = std::max(max_x, static_cast<double>(point.x));
    min_y = std::min(min_y, static_cast<double>(point.y));
    max_y = std::max(max_y, static_cast<double>(point.y));
  }
  if (min_x > max_x) {
    std::printf("没有落在障碍高度区间内的点，请检查 z 参数\n");
    return 1;
  }

  constexpr double kPadding = 0.50;
  min_x -= kPadding;
  min_y -= kPadding;
  max_x += kPadding;
  max_y += kPadding;

  const int width = static_cast<int>(std::ceil((max_x - min_x) / options.resolution));
  const int height = static_cast<int>(std::ceil((max_y - min_y) / options.resolution));
  if (width <= 0 || height <= 0 || width > 8000 || height > 8000) {
    std::printf("栅格尺寸异常: %d x %d\n", width, height);
    return 1;
  }

  // -1 未知, 0 占用, 254 空闲
  std::vector<int16_t> grid(static_cast<std::size_t>(width) * height, -1);
  std::vector<uint16_t> obstacle_hits(static_cast<std::size_t>(width) * height, 0);
  std::vector<uint16_t> free_hits(static_cast<std::size_t>(width) * height, 0);
  auto cellIndex = [&](double x, double y) {
      const int col = std::clamp(
        static_cast<int>((x - min_x) / options.resolution), 0, width - 1);
      const int row = height - 1 - std::clamp(
        static_cast<int>((y - min_y) / options.resolution), 0, height - 1);
      return static_cast<std::size_t>(row * width + col);
    };

  constexpr double kMinRange = 0.40;      // 过滤机器人自身/雷达近处噪点
  constexpr uint16_t kObstacleHits = 3;   // 至少 3 个点才认为是障碍

  std::size_t free_points = 0;
  std::size_t obstacle_points = 0;
  for (const auto & point : cloud) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
      continue;
    }
    if (std::hypot(point.x, point.y) < kMinRange) {
      continue;
    }
    if (point.z <= obstacle_low) {
      ++free_hits[cellIndex(point.x, point.y)];
      ++free_points;
    } else if (point.z >= obstacle_low && point.z <= obstacle_high) {
      ++obstacle_hits[cellIndex(point.x, point.y)];
      ++obstacle_points;
    }
  }

  for (std::size_t i = 0; i < grid.size(); ++i) {
    if (obstacle_hits[i] >= kObstacleHits) {
      grid[i] = 0;
    } else if (obstacle_hits[i] == 0 && free_hits[i] > 0) {
      grid[i] = 254;
    }
  }

  // 去掉面积过小的孤立障碍连通域（点云拖影/噪点）。
  {
    std::vector<uint8_t> visited(grid.size(), 0);
    std::vector<int> stack;
    for (int row = 0; row < height; ++row) {
      for (int col = 0; col < width; ++col) {
        const int start = row * width + col;
        if (grid[static_cast<std::size_t>(start)] != 0 ||
          visited[static_cast<std::size_t>(start)] != 0)
        {
          continue;
        }
        stack.clear();
        stack.push_back(start);
        visited[static_cast<std::size_t>(start)] = 1;
        std::vector<int> component;
        while (!stack.empty()) {
          const int current = stack.back();
          stack.pop_back();
          component.push_back(current);
          const int cx = current % width;
          const int cy = current / width;
          const int neighbors[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
          for (const auto & offset : neighbors) {
            const int nx = cx + offset[0];
            const int ny = cy + offset[1];
            if (nx < 0 || nx >= width || ny < 0 || ny >= height) {
              continue;
            }
            const int next = ny * width + nx;
            if (grid[static_cast<std::size_t>(next)] == 0 &&
              visited[static_cast<std::size_t>(next)] == 0)
            {
              visited[static_cast<std::size_t>(next)] = 1;
              stack.push_back(next);
            }
          }
        }
        if (component.size() < 25U) {
          for (const int cell : component) {
            grid[static_cast<std::size_t>(cell)] =
              free_hits[static_cast<std::size_t>(cell)] > 0 ? 254 : -1;
          }
        }
      }
    }
  }

  // 去掉孤立障碍点（点云噪声/拖影），保留连续墙体。
  for (int row = 1; row < height - 1; ++row) {
    for (int col = 1; col < width - 1; ++col) {
      const std::size_t index = static_cast<std::size_t>(row * width + col);
      if (grid[index] != 0) {
        continue;
      }
      int occupied_neighbors = 0;
      for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
          if (dr == 0 && dc == 0) {
            continue;
          }
          if (grid[static_cast<std::size_t>((row + dr) * width + col + dc)] == 0) {
            ++occupied_neighbors;
          }
        }
      }
      if (occupied_neighbors == 0) {
        grid[index] = free_hits[index] > 0 ? 254 : -1;
      }
    }
  }

  // 膨胀一圈，封闭点云稀疏造成的栅格缝隙。
  std::vector<int16_t> dilated = grid;
  for (int row = 1; row < height - 1; ++row) {
    for (int col = 1; col < width - 1; ++col) {
      const std::size_t index = static_cast<std::size_t>(row * width + col);
      if (grid[index] != 254) {
        continue;
      }
      bool near_obstacle = false;
      for (int dr = -1; dr <= 1 && !near_obstacle; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
          if (grid[static_cast<std::size_t>((row + dr) * width + col + dc)] == 0) {
            near_obstacle = true;
            break;
          }
        }
      }
      if (near_obstacle) {
        dilated[index] = 0;
      }
    }
  }

  const std::string pgm_path = options.output_prefix + ".pgm";
  std::ofstream pgm(pgm_path, std::ios::binary);
  if (!pgm) {
    std::printf("无法写入: %s\n", pgm_path.c_str());
    return 1;
  }
  pgm << "P5\n" << width << ' ' << height << "\n255\n";
  for (const auto value : dilated) {
    const uint8_t pixel = value < 0 ? 205 : static_cast<uint8_t>(value);
    pgm.write(reinterpret_cast<const char *>(&pixel), 1);
  }
  pgm.close();

  const std::string yaml_path = options.output_prefix + ".yaml";
  std::ofstream yaml(yaml_path);
  if (!yaml) {
    std::printf("无法写入: %s\n", yaml_path.c_str());
    return 1;
  }
  yaml << "image: " << pgm_path.substr(pgm_path.find_last_of('/') + 1) << '\n'
       << "mode: trinary\n"
       << "resolution: " << options.resolution << '\n'
       << "origin: [" << min_x << ", " << min_y << ", 0.0]\n"
       << "negate: 0\n"
       << "occupied_thresh: 0.65\n"
       << "free_thresh: 0.25\n";

  std::printf(
    "点云: %zu 点, 地面 z=%.3f m, 障碍带 [%.3f, %.3f] m\n",
    cloud.size(), ground_z, obstacle_low, obstacle_high);
  std::printf(
    "地图: %d x %d, 分辨率 %.3f m, 原点 (%.2f, %.2f), 空闲点 %zu, 障碍点 %zu\n",
    width, height, options.resolution, min_x, min_y, free_points, obstacle_points);
  std::printf("已输出 %s 和 %s\n", pgm_path.c_str(), yaml_path.c_str());
  return 0;
}
