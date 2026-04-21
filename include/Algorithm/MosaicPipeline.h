#pragma once

#include <string>
#include <vector>

namespace RSPIP::Algorithm {

<<<<<<< HEAD
/**
 * @brief MOSAIC 处理状态码。
 *
 * 约定：调用方优先判断 @ref MosaicResponse::IsSuccess ，
 * 失败时结合 status 与 message 进行错误处理。
 */
enum class MosaicStatus {
    /** 处理成功。 */
    Ok = 0,
    /** 参数非法，例如缺少必填字段或边界范围不合法。 */
    InvalidArgument = 1001,
    /** 输入路径不存在。 */
    InputNotFound = 1002,
    /** 未找到可参与处理的有效候选影像。 */
    NoCandidateImages = 1003,
    /** 网格生成失败。 */
    GridGenerationFailed = 1004,
    /** 镶嵌构建失败。 */
    MosaicBuildFailed = 1005,
};

/**
 * @brief 地理范围定义（WGS84 经纬度）。
 */
struct GeoBounds {
    /** 最小经度。 */
    double minX = 0.0;
    /** 最大经度。 */
    double maxX = 0.0;
    /** 最小纬度。 */
    double minY = 0.0;
    /** 最大纬度。 */
    double maxY = 0.0;
};

/**
 * @brief MOSAIC 请求参数。
 *
 * 必填字段：
 * - inputDir
 * - outputDir
 * - toiDate
 * - bounds
 * - referenceBaseMapPath
 */
struct MosaicRequest {
    /** SAFE 数据目录。 */
    std::string inputDir;
    /** 输出目录，不存在时将自动创建。 */
    std::string outputDir;
    /** 目标日期，建议格式 YYYYMMDD。 */
    std::string toiDate;
    /** 处理空间范围。 */
    GeoBounds bounds;
    /** 参考底图路径。 */
    std::string referenceBaseMapPath;

    /** 网格大小（度），默认 0.05。 */
    double gridSize = 0.05;
    /** 输出镶嵌图文件名，默认 mosaic.tif。 */
    std::string outputMosaicFileName = "mosaic.tif";
    /** 输出网格结果文件名，默认 grid_result.shp。 */
    std::string outputGridFileName = "grid_result.shp";

    /** 可选：PROJ_LIB 配置值。 */
    std::string projLibPath;
    /** 可选：PROJ_DATA 配置值。 */
    std::string projDataPath;
};

/**
 * @brief MOSAIC 处理结果。
 */
struct MosaicResponse {
    /** 最终状态码。 */
    MosaicStatus status = MosaicStatus::Ok;
    /** 状态说明或错误原因。 */
    std::string message;

    /** 输出镶嵌图路径。 */
    std::string mosaicPath;
    /** 输出网格结果路径。 */
    std::string gridResultPath;

    /** 扫描到的 SAFE 目录数。 */
    int discoveredSafeCount = 0;
    /** 有效候选影像数。 */
    int validCandidateCount = 0;
    /** 目标网格总数。 */
    int targetGridCount = 0;
    /** 被覆盖网格数。 */
    int coveredGridCount = 0;
    /** 参与最终结果的影像数量。 */
    int usedImageCount = 0;

    /**
     * @brief 判断流程是否成功。
     * @return 成功返回 true，否则 false。
     */
=======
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

>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
    bool IsSuccess() const {
        return status == MosaicStatus::Ok;
    }
};

<<<<<<< HEAD
/**
 * @brief MOSAIC 流水线抽象接口。
 */
class IMosaicPipeline {
public:
    virtual ~IMosaicPipeline() = default;

    /**
     * @brief 执行完整处理流程。
     * @param request 处理请求参数。
     * @return 结构化处理结果。
     */
    virtual MosaicResponse Run(const MosaicRequest& request) = 0;
};

/**
 * @brief 默认 MOSAIC 流水线实现。
 */
class DefaultMosaicPipeline final : public IMosaicPipeline {
public:
    /**
     * @brief 运行默认处理流水线。
     * @param request 请求参数。
     * @return 处理结果。
     */
=======
class IMosaicPipeline {
public:
    virtual ~IMosaicPipeline() = default;
    virtual MosaicResponse Run(const MosaicRequest& request) = 0;
};

class DefaultMosaicPipeline final : public IMosaicPipeline {
public:
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
    MosaicResponse Run(const MosaicRequest& request) override;
};

// 从 JSON 文件加载请求参数。
// 返回 true 表示加载成功，false 表示失败，错误信息写入 errorMessage。
<<<<<<< HEAD
/**
 * @brief 从 JSON 文件加载 MosaicRequest。
 * @param jsonPath JSON 配置文件路径。
 * @param request 输出参数，加载成功后填充。
 * @param errorMessage 输出参数，加载失败时写入错误原因。
 * @return 成功返回 true，失败返回 false。
 */
=======
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
bool LoadMosaicRequestFromJson(const std::string& jsonPath,
                               MosaicRequest& request,
                               std::string& errorMessage);

} // namespace RSPIP::Algorithm
