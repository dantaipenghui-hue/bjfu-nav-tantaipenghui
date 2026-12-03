#ifndef A_STAR_PLANNER__MAP_IO_HPP_
#define A_STAR_PLANNER__MAP_IO_HPP_

#include <string>

#include "a_star_planner/a_star_planner.hpp"

namespace a_star_planner
{

/// 读取 PGM(P5) 栅格地图：像素 <50 视为占据，>250 视为空闲，其余为未知。
bool loadPgmMap(
  const std::string & pgm_path,
  double resolution,
  double origin_x,
  double origin_y,
  GridMap & map,
  std::string & error);

}  // namespace a_star_planner

#endif  // A_STAR_PLANNER__MAP_IO_HPP_
