// 体素下采样点云，减小仓库体积。
// 用法: pcd_downsample <input.pcd> <output.pcd> [leaf_size=0.05]

#include <pcl/filters/voxel_grid.h>
#include <pcl/io/pcd_io.h>
#include <pcl/point_types.h>

#include <cstdio>
#include <string>

int main(int argc, char ** argv)
{
  if (argc < 3) {
    std::printf("用法: %s <input.pcd> <output.pcd> [leaf_size=0.05]\n", argv[0]);
    return 1;
  }
  const float leaf = argc > 3 ? std::stof(argv[3]) : 0.05F;

  pcl::PointCloud<pcl::PointXYZ>::Ptr cloud(new pcl::PointCloud<pcl::PointXYZ>);
  if (pcl::io::loadPCDFile<pcl::PointXYZ>(argv[1], *cloud) != 0) {
    std::printf("读取失败: %s\n", argv[1]);
    return 1;
  }

  pcl::PointCloud<pcl::PointXYZ>::Ptr filtered(new pcl::PointCloud<pcl::PointXYZ>);
  pcl::VoxelGrid<pcl::PointXYZ> voxel;
  voxel.setInputCloud(cloud);
  voxel.setLeafSize(leaf, leaf, leaf);
  voxel.filter(*filtered);
  pcl::io::savePCDFileBinary(argv[2], *filtered);

  std::printf("下采样: %zu -> %zu 点, 已保存 %s\n",
    cloud->size(), filtered->size(), argv[2]);
  return 0;
}
