#pragma once

#include <string>
#include <vector>

namespace RSPIP::Algorithm {

enum class MosaicStatus {
    Ok = 0,
    InvalidArgument = 1001,
    InputNotFound = 1002,
    NoCandidateImages = 1003,
    GridGenerationFailed = 1004,
    MosaicBuildFailed = 1005,
};

struct GeoBounds {
    double minX = 0.0;
    double maxX = 0.0;
    double minY = 0.0;
    double maxY = 0.0;
};

struct MosaicRequest {
    std::string inputDir;
    std::string outputDir;
    std::string toiDate;
    GeoBounds bounds;
    std::string referenceBaseMapPath;

    double gridSize = 0.05;
    std::string outputMosaicFileName = "mosaic.tif";
    std::string outputGridFileName = "grid_result.shp";

    std::string projLibPath;
    std::string projDataPath;
};

struct MosaicResponse {
    MosaicStatus status = MosaicStatus::Ok;
    std::string message;

    std::string mosaicPath;
    std::string gridResultPath;

    int discoveredSafeCount = 0;
    int validCandidateCount = 0;
    int targetGridCount = 0;
    int coveredGridCount = 0;
    int usedImageCount = 0;

    bool IsSuccess() const {
        return status == MosaicStatus::Ok;
    }
};

class IMosaicPipeline {
public:
    virtual ~IMosaicPipeline() = default;
    virtual MosaicResponse Run(const MosaicRequest& request) = 0;
};

class DefaultMosaicPipeline final : public IMosaicPipeline {
public:
    MosaicResponse Run(const MosaicRequest& request) override;
};

// 从 JSON 文件加载请求参数。
// 返回 true 表示加载成功，false 表示失败，错误信息写入 errorMessage。
bool LoadMosaicRequestFromJson(const std::string& jsonPath,
                               MosaicRequest& request,
                               std::string& errorMessage);

} // namespace RSPIP::Algorithm
