#include "Algorithm/Selection/CloudMask.h"
#include <algorithm>
#include <cmath>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

double CloudMask::GetLocalClearRatio(double rMinX, double rMaxX, double rMinY, double rMaxY) const {
    if (data.empty()) return 0.0;

    // === 【核心修复】：计算这个网格在理论上应该包含的“总面积（像元数）” ===
    double gridWidth = std::abs(rMaxX - rMinX);
    double gridHeight = std::abs(rMaxY - rMinY);
    double expectedTotal = (gridWidth / std::abs(pixelWidth)) * (gridHeight / std::abs(pixelHeight));

    // 如果网格面积异常，直接给 0 分
    if (expectedTotal <= 0) return 0.0;

    // 严防数组越界：计算实际能在影像数组里扫描的起止行列号
    int startX = std::max<int>(0, (int)std::floor((rMinX - minX) / pixelWidth));
    int endX = std::min<int>(width - 1, (int)std::ceil((rMaxX - minX) / pixelWidth));
    int startY = std::max<int>(0, (int)std::floor((rMaxY - maxY) / pixelHeight)); 
    int endY = std::min<int>(height - 1, (int)std::ceil((rMinY - maxY) / pixelHeight));
    
    // 如果网格完全在影像外，直接返回 0
    if (startX > endX || startY > endY) return 0.0;

    int clear = 0;
    for (int y = startY; y <= endY; ++y) {
        for (int x = startX; x <= endX; ++x) {
            // 只有 SCL 和亮度双重校验通过的优质像元，才被标记为 1
            if (data[y * width + x] == 1) { 
                clear++; 
            }
        }
    }

    // === 【致命一击】：用实际的优质像元数，除以网格的理论总面积！ ===
    // 这样边缘只有一半数据的网格，得分绝对不会超过 0.5！
    return (double)clear / expectedTotal;
}

}
}
}