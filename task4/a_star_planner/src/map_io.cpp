#include "a_star_planner/map_io.hpp"

#include <cctype>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace a_star_planner
{
namespace
{
bool readToken(std::ifstream & stream, std::string & token)
{
  token.clear();
  char ch = 0;
  while (stream.get(ch)) {
    if (std::isspace(static_cast<unsigned char>(ch))) {
      if (!token.empty()) {
        return true;
      }
      continue;
    }
    if (ch == '#') {
      std::string ignored;
      std::getline(stream, ignored);
      continue;
    }
    token.push_back(ch);
    if (token.size() > 32U) {
      return false;
    }
  }
  return !token.empty();
}
}  // namespace

bool loadPgmMap(
  const std::string & pgm_path,
  double resolution,
  double origin_x,
  double origin_y,
  GridMap & map,
  std::string & error)
{
  std::ifstream stream(pgm_path, std::ios::binary);
  if (!stream) {
    error = "无法打开地图文件: " + pgm_path;
    return false;
  }

  std::string token;
  if (!readToken(stream, token) || token != "P5") {
    error = "仅支持二进制 PGM(P5) 地图";
    return false;
  }

  int width = 0;
  int height = 0;
  int max_value = 0;
  if (!readToken(stream, token)) {
    error = "地图头部缺少宽度";
    return false;
  }
  width = std::stoi(token);
  if (!readToken(stream, token)) {
    error = "地图头部缺少高度";
    return false;
  }
  height = std::stoi(token);
  if (!readToken(stream, token)) {
    error = "地图头部缺少灰度上限";
    return false;
  }
  max_value = std::stoi(token);

  if (width <= 0 || height <= 0 || max_value <= 0 || max_value > 255) {
    error = "地图头部参数非法";
    return false;
  }

  std::vector<uint8_t> pixels(static_cast<std::size_t>(width) * height);
  stream.read(reinterpret_cast<char *>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
  if (stream.gcount() != static_cast<std::streamsize>(pixels.size())) {
    error = "地图像素数据不完整";
    return false;
  }

  map.width = width;
  map.height = height;
  map.resolution = resolution;
  map.origin_x = origin_x;
  map.origin_y = origin_y;
  map.data.assign(pixels.size(), 0);

  for (std::size_t i = 0; i < pixels.size(); ++i) {
    const uint8_t value = pixels[i];
    if (value < 50U) {
      map.data[i] = 100;
    } else if (value > 250U) {
      map.data[i] = 0;
    } else {
      map.data[i] = -1;
    }
  }

  return true;
}

}  // namespace a_star_planner
