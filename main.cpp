#include "Algorithm/Selection/MetadataExtractor.h"
#include "Algorithm/Selection/AdaptiveGridManager.h"
#include "Algorithm/Selection/UcsTileSelection.h"
#include "Algorithm/Selection/MosaicBuilder.h"
#include "Util/SuperDebug.hpp"
#include <gdal_priv.h>
#include <vector>
#include <string>
#include <filesystem>

using namespace RSPIP::Algorithm::Selection;
namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    if (argc < 9) {
        SuperDebug::Error("用法: ./SelectionStandalone <输入目录> <输出目录> <目标日期> <MinX> <MaxX> <MinY> <MaxY> <全省参考底图路径>");
        return -1;
    }

    std::string inputDir = argv[1];
    std::string outDir = argv[2];
    std::string toiDate = argv[3];
    double minX = std::stod(argv[4]);
    double maxX = std::stod(argv[5]);
    double minY = std::stod(argv[6]);
    double maxY = std::stod(argv[7]);
    
    // 【修改点 2】：捕获传入的参考底图路径
    std::string refBaseMap = argv[8]; 

    GDALAllRegister();
    CPLSetConfigOption("GDAL_FILENAME_IS_UTF8", "NO");
    CPLSetConfigOption("GDAL_MAX_DATASET_POOL_SIZE", "1024");
    CPLSetConfigOption("PROJ_LIB", "/mnt/rxm/sentinel_env/share/proj");
    CPLSetConfigOption("PROJ_DATA", "/mnt/rxm/sentinel_env/share/proj");
   
    if (!fs::exists(inputDir)) {
        SuperDebug::Error("找不到影像目录: {}", inputDir);
        return -1;
    }

    if (!fs::exists(outDir)) {
        fs::create_directories(outDir);
    }

    std::vector<std::string> imagePaths;
    for (const auto& entry : fs::directory_iterator(inputDir)) {
        if (entry.is_directory() && entry.path().string().find(".SAFE") != std::string::npos) {
            imagePaths.push_back(entry.path().string());
        }
    }
    
    SuperDebug::Info("自动扫描完毕，共发现 {} 景候选影像", imagePaths.size());

    SuperDebug::Info("\n=== 第一步：提取数据元数据与云掩膜 ===");
    std::vector<ImageMetadata> candidates;
    for (size_t i = 0; i < imagePaths.size(); ++i) {
        ImageMetadata meta = MetadataExtractor::Extract(imagePaths[i]);
        if (meta.footprint) candidates.push_back(std::move(meta));
    }

    SuperDebug::Info("\n=== 第二步：按经纬度铺设自适应网格 ===");
    AdaptiveGridManager gridManager(0.05); 
    
    if (gridManager.GenerateGridsFromBounds(minX, maxX, minY, maxY)) {
        SuperDebug::Info("\n=== 第三步：基于 TOI 的 UCS 寻优 ===");
        UcsTileSelection::RunSearch(gridManager.GetMutableGrids(), candidates, toiDate);
        gridManager.ExportGridToShapefile(outDir + "/grid_result.shp", candidates);

        SuperDebug::Info("\n=== 第四步：执行大图匀色与镶嵌 ===");
        // 【修改点 3】：将捕获到的底图路径传入 Build 接口
        MosaicBuilder::Build(gridManager.GetMutableGrids(), candidates, outDir + "/haiyang_mosaic.tif", refBaseMap);
    }

    GDALDestroyDriverManager();
    return 0;
}