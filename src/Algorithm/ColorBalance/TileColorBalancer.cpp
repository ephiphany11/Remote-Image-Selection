#include "Algorithm/ColorBalance/TileColorBalancer.h"
#include "Algorithm/ColorBalance/starfm.h"
#include <filesystem>
#include <iostream>

// 声明外部函数
extern bool ExtractAndMatchReference(const std::string& bigRefPath, const std::string& tilePath, const std::string& outRefTilePath);
extern int colorbalance_image2image_RGB(std::string RootPath1, std::string RootPath2, std::string RootPath3);

namespace fs = std::filesystem;

namespace RSPIP::Algorithm::ColorBalance {

bool TileColorBalancer::ProcessTile(const std::string& inputTileH1, 
                                    const std::string& bigRefBaseMap, 
                                    const std::string& outputBalanced) {
    fs::path outPath(outputBalanced);
    std::string baseDir = outPath.parent_path().string();
    std::string stem = outPath.stem().string();

    std::string refTileUpL2 = baseDir + "/" + stem + "_refup.tif";
    std::string virtualLowL1 = baseDir + "/" + stem + "_vlow.tif";

    if (!ExtractAndMatchReference(bigRefBaseMap, inputTileH1, refTileUpL2)) {
        std::cerr << "错误：从大底图中提取参考瓦片失败！" << std::endl;
        return false;
    }

    if (colorbalance_image2image_RGB(refTileUpL2, inputTileH1, virtualLowL1) != 0) {
        std::cerr << "错误：生成虚拟低分影像失败！" << std::endl;
        return false;
    }

    STARFM_Optimized<GByte> starfm;
    bool success = starfm.ProcessFullImage(inputTileH1, virtualLowL1, refTileUpL2, outputBalanced);

    if (success) {
        std::error_code ec;
        fs::remove(refTileUpL2, ec);
        fs::remove(virtualLowL1, ec);
    }

    return success;
}

}