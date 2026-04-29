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
    // 返回 std::pair<有效物理覆盖率, 晴空率>
    std::pair<double, double> GetLocalCoverage(double rMinX, double rMaxX, double rMinY, double rMaxY) const;
};

}
}
}