#pragma once
#include "Algorithm/Selection/AdaptiveGridManager.h"
#include <vector>
#include <string>

namespace RSPIP::Algorithm::Selection {

class MosaicBuilder {
public:
    // 主调度函数不变
    static bool Build(const std::vector<GridCell>& grids, 
                      const std::vector<ImageMetadata>& candidates, 
                      const std::string& outTiffPath,
                      const std::string& refBaseMapPath);

private:
    // 新增：利用 GDAL VRT 进行极速无缝硬拼的函数
    static bool DirectMosaic(const std::vector<std::string>& tileTiffs, 
                             const std::string& outTiffPath);
};

}