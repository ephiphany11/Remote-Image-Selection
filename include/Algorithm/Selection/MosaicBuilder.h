#pragma once
#include <vector>
#include <string>
#include "Algorithm/Selection/ImageMetadata.h"
#include "Algorithm/Selection/AdaptiveGridManager.h" // 确保能拿到 GridCell 结构体

namespace RSPIP {
namespace Algorithm {
namespace Selection {

class MosaicBuilder {
public:
    // 【修改核心】传入网格状态和候选影像集合，用于生成精确的 Cutline
    static bool Build(const std::vector<GridCell>& grids, 
                      const std::vector<ImageMetadata>& candidates, 
                      const std::string& outTiffPath,
                      const std::string& refBaseMapPath);
};

}
}
}