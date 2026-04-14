#pragma once
#include <vector>
#include <cstdint>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

struct CloudMask {
    int width = 0;
    int height = 0;
    double minX = 0.0;
    double maxY = 0.0;
    double pixelWidth = 0.0;
    double pixelHeight = 0.0;
    std::vector<uint8_t> data;

    // 计算局部晴空率的完美函数声明
    double GetLocalClearRatio(double rMinX, double rMaxX, double rMinY, double rMaxY) const;
};

}
}
}