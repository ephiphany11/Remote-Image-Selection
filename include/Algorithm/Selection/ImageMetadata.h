#pragma once
#include <string>
#include <vector>
#include "Algorithm/Selection/CloudMask.h" // 确保你的掩膜头文件路径正确

// 如果你之前有前向声明 OGRGeometry，保留它
class OGRGeometry;

namespace RSPIP {
namespace Algorithm {
namespace Selection {

struct ImageMetadata {
    std::string filePath;
    std::string fileName;
    std::string dateStr;           // 成像日期 YYYYMMDD
    std::string nativeProjWKT;     // 原生投影系 WKT
    OGRGeometry* footprint = nullptr; // 地理边界多边形

    double score = 0.0;            // 整体晴空率得分 (0~1)
    double cloudPercent = 0.0;     // 云量百分比 (0~100)

    // === 本次新增的核心质量评估指标 ===
    double averageGradient = 0.0;  // 平均梯度 (反映图像清晰度和细节反差)
    double entropy = 0.0;          // 信息熵 (反映图像信息丰富度，可过滤雾霾)

    CloudMask mask;                // 二值化云掩膜 (1为晴空，0为非晴空)

    ImageMetadata() = default;
    
    // 禁用拷贝，强制使用移动语义，防止大数据量 mask 频繁拷贝导致内存爆炸
    ImageMetadata(const ImageMetadata&) = delete;
    ImageMetadata& operator=(const ImageMetadata&) = delete;
    ImageMetadata(ImageMetadata&& other) noexcept;
    ImageMetadata& operator=(ImageMetadata&& other) noexcept;

    ~ImageMetadata();
};

}
}
}