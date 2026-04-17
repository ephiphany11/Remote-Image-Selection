#pragma once
#include <vector>
#include <string>
#include "Algorithm/Selection/ImageMetadata.h"
#include "Algorithm/Selection/AdaptiveGridManager.h"

namespace RSPIP {
namespace Algorithm {
namespace Selection {

class MosaicBuilder {
public:
    static bool Build(const std::vector<GridCell>& grids, 
                      const std::vector<ImageMetadata>& candidates, 
                      const std::string& outTiffPath,
                      const std::string& refBaseMapPath);

private:
    // 计算并生成单景影像的权重图 (0.0~1.0 浮点型)
    static bool GenerateWeightMap(const std::string& inputTiff, const std::string& outputWeightTiff);
    
    // 执行基于距离权重的分块羽化融合
    static bool DistanceWeightedBlend(const std::vector<std::string>& tileTiffs,
                                      const std::vector<std::string>& weightTiffs,
                                      const std::string& outTiffPath,
                                      double globalMinX, double globalMinY, 
                                      double globalMaxX, double globalMaxY);
};

}
}
}