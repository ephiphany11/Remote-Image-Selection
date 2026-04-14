#pragma once
#include <vector>
#include <string>
#include "Algorithm/Selection/ImageMetadata.h"
#include "Algorithm/Selection/AdaptiveGridManager.h" 

namespace RSPIP {
namespace Algorithm {
namespace Selection {

class UcsTileSelection {
public:
    // 核心接口：执行顾及感兴趣时刻(TOI)的一致代价搜索
    static void RunSearch(std::vector<GridCell>& grids, 
                          const std::vector<ImageMetadata>& candidates, 
                          const std::string& toiDate);

private:
    // 计算 YYYYMMDD 格式的时间差（天数）
    static int CalculateDaysDiff(const std::string& date1, const std::string& date2);
};

}
}
}