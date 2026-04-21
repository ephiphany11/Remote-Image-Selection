#include "Algorithm/MosaicPipeline.h"
#include "Util/SuperDebug.hpp"
#include <string>

using namespace RSPIP::Algorithm;

int main(int argc, char* argv[]) {
    MosaicRequest request;
    request.gridSize = 0.05;
    request.outputMosaicFileName = "haiyang.tif";
    request.outputGridFileName = "grid_result.shp";

    if (argc == 3 && std::string(argv[1]) == "--config") {
        std::string errorMessage;
        if (!LoadMosaicRequestFromJson(argv[2], request, errorMessage)) {
            SuperDebug::Error("配置加载失败: {}", errorMessage);
            return static_cast<int>(MosaicStatus::InvalidArgument);
        }
    } else {
        if (argc < 9) {
            SuperDebug::Error("用法1: ./SelectionStandalone <输入目录> <输出目录> <目标日期> <MinX> <MaxX> <MinY> <MaxY> <全省参考底图路径>");
            SuperDebug::Error("用法2: ./SelectionStandalone --config <配置JSON路径>");
            return -1;
        }

        request.inputDir = argv[1];
        request.outputDir = argv[2];
        request.toiDate = argv[3];
        request.bounds.minX = std::stod(argv[4]);
        request.bounds.maxX = std::stod(argv[5]);
        request.bounds.minY = std::stod(argv[6]);
        request.bounds.maxY = std::stod(argv[7]);
        request.referenceBaseMapPath = argv[8];
    }

<<<<<<< HEAD
    SuperDebug::Info("\n=== 第二步：按经纬度铺设自适应网格 ===");
    AdaptiveGridManager gridManager(0.05); 
    
    if (gridManager.GenerateGridsFromBounds(minX, maxX, minY, maxY)) {
        SuperDebug::Info("\n=== 第三步：基于 TOI 的 UCS 寻优 ===");
        UcsTileSelection::RunSearch(gridManager.GetMutableGrids(), candidates, toiDate);
        gridManager.ExportGridToShapefile(outDir + "/grid_result.shp", candidates);

        SuperDebug::Info("\n=== 第四步：执行大图匀色与镶嵌 ===");
        // 【修改点 3】：将捕获到的底图路径传入 Build 接口
        MosaicBuilder::Build(gridManager.GetMutableGrids(), candidates, outDir + "/shandong.tif", refBaseMap);
=======
    DefaultMosaicPipeline pipeline;
    const MosaicResponse response = pipeline.Run(request);
    if (!response.IsSuccess()) {
        SuperDebug::Error("处理失败，错误码: {}, 原因: {}", static_cast<int>(response.status), response.message);
        return static_cast<int>(response.status);
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
    }

    SuperDebug::Info("处理完成，输出影像: {}", response.mosaicPath);
    SuperDebug::Info("网格结果: {}", response.gridResultPath);
    SuperDebug::Info("候选影像: {}, 有效影像: {}, 覆盖网格: {}/{}", 
                     response.discoveredSafeCount,
                     response.validCandidateCount,
                     response.coveredGridCount,
                     response.targetGridCount);

    return 0;
}