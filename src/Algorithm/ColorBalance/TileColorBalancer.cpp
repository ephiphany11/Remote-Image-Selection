#include "Algorithm/ColorBalance/TileColorBalancer.h"
#include "Algorithm/ColorBalance/starfm.h"
#include <filesystem>
#include <iostream>

// 声明我们要用到的另外两个 cpp 里的函数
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

    // 存放临时的过渡文件
    std::string refTileUpL2 = baseDir + "/" + stem + "_refup.tif";
    std::string virtualLowL1 = baseDir + "/" + stem + "_vlow.tif";

    // 步骤1：抠取底图并强制对齐尺寸和 Alpha 波段
    if (!ExtractAndMatchReference(bigRefBaseMap, inputTileH1, refTileUpL2)) {
        std::cerr << "错误：从大底图中提取参考瓦片失败！" << std::endl;
        return false;
    }

    // 步骤2：色彩重构 (注意：参数1提供结构，参数2提供色彩)
    if (colorbalance_image2image_RGB(refTileUpL2, inputTileH1, virtualLowL1) != 0) {
        std::cerr << "错误：生成虚拟低分影像失败！" << std::endl;
        return false;
    }

    // 步骤3：STARFM 金字塔重构融合
    STARFM_Optimized<GByte> starfm;
    bool success = starfm.ProcessFullImage(inputTileH1, virtualLowL1, refTileUpL2, outputBalanced);

    // 步骤4：打扫战场
    if (success) {
        std::error_code ec;
        fs::remove(refTileUpL2, ec);
        fs::remove(virtualLowL1, ec);
    }

    return success;
}

}