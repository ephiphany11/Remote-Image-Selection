#include "Algorithm/Selection/CloudMask.h"
#include <algorithm>
#include <cmath>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

std::pair<double, double> CloudMask::GetLocalCoverage(double rMinX, double rMaxX, double rMinY, double rMaxY) const {
    if (data.empty()) return {0.0, 0.0};

    // 计算理论网格总像元数
    double gridWidth = std::abs(rMaxX - rMinX);
    double gridHeight = std::abs(rMaxY - rMinY);
    double expectedTotal = (gridWidth / std::abs(pixelWidth)) * (gridHeight / std::abs(pixelHeight));

    if (expectedTotal <= 0) return {0.0, 0.0};

    // 计算云掩膜中对应区域的像素范围
    int startX = std::max<int>(0, (int)std::floor((rMinX - minX) / pixelWidth));
    int endX = std::min<int>(width - 1, (int)std::ceil((rMaxX - minX) / pixelWidth));
    int startY = std::max<int>(0, (int)std::floor((rMaxY - maxY) / pixelHeight)); 
    int endY = std::min<int>(height - 1, (int)std::ceil((rMinY - maxY) / pixelHeight));
    
    if (startX > endX || startY > endY) return {0.0, 0.0};

    int clearCount = 0;
    int validCount = 0;
    for (int y = startY; y <= endY; ++y) {
        for (int x = startX; x <= endX; ++x) {
            uint8_t val = data[y * width + x];//
            if (val > 0) validCount++;  // 状态 1(云) 和 2(晴) 都算作有效覆盖
            if (val == 2) clearCount++; // 
        }
    }

    return {(double)validCount / expectedTotal, (double)clearCount / expectedTotal};
}
}
}
}