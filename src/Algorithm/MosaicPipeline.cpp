#include "Algorithm/MosaicPipeline.h"

#include "Algorithm/Selection/AdaptiveGridManager.h"
#include "Algorithm/Selection/MetadataExtractor.h"
#include "Algorithm/Selection/MosaicBuilder.h"
#include "Algorithm/Selection/UcsTileSelection.h"
#include "Util/SuperDebug.hpp"

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <set>

#include <gdal_priv.h>

namespace fs = std::filesystem;

namespace RSPIP::Algorithm {

using RSPIP::Algorithm::Selection::AdaptiveGridManager;
using RSPIP::Algorithm::Selection::ImageMetadata;
using RSPIP::Algorithm::Selection::MosaicBuilder;
using RSPIP::Algorithm::Selection::MetadataExtractor;
using RSPIP::Algorithm::Selection::UcsTileSelection;

static bool ExtractStringField(const std::string& text,
                               const std::string& key,
                               std::string& outValue) {
    const std::regex pattern("\"" + key + "\"\\s*:\\s*\"([^\"]*)\"");
    std::smatch match;
    if (!std::regex_search(text, match, pattern) || match.size() < 2) {
        return false;
    }
    outValue = match[1].str();
    return true;
}

static bool ExtractDoubleField(const std::string& text,
                               const std::string& key,
                               double& outValue) {
    const std::regex pattern("\"" + key + "\"\\s*:\\s*(-?[0-9]+(?:\\.[0-9]+)?(?:[eE][+-]?[0-9]+)?)");
    std::smatch match;
    if (!std::regex_search(text, match, pattern) || match.size() < 2) {
        return false;
    }
    outValue = std::stod(match[1].str());
    return true;
}

bool LoadMosaicRequestFromJson(const std::string& jsonPath,
                               MosaicRequest& request,
                               std::string& errorMessage) {
    std::ifstream ifs(jsonPath);
    if (!ifs) {
        errorMessage = "无法打开配置文件: " + jsonPath;
        return false;
    }

    std::ostringstream oss;
    oss << ifs.rdbuf();
    const std::string text = oss.str();

    const bool okInput = ExtractStringField(text, "inputDir", request.inputDir);
    const bool okOutput = ExtractStringField(text, "outputDir", request.outputDir);
    const bool okToi = ExtractStringField(text, "toiDate", request.toiDate);
    const bool okRef = ExtractStringField(text, "referenceBaseMapPath", request.referenceBaseMapPath);
    const bool okMinX = ExtractDoubleField(text, "minX", request.bounds.minX);
    const bool okMaxX = ExtractDoubleField(text, "maxX", request.bounds.maxX);
    const bool okMinY = ExtractDoubleField(text, "minY", request.bounds.minY);
    const bool okMaxY = ExtractDoubleField(text, "maxY", request.bounds.maxY);

    if (!(okInput && okOutput && okToi && okRef && okMinX && okMaxX && okMinY && okMaxY)) {
        errorMessage = "配置缺少必填字段，至少需要 inputDir/outputDir/toiDate/referenceBaseMapPath/minX/maxX/minY/maxY";
        return false;
    }

    // 可选字段
    (void)ExtractDoubleField(text, "gridSize", request.gridSize);
    (void)ExtractStringField(text, "outputMosaicFileName", request.outputMosaicFileName);
    (void)ExtractStringField(text, "outputGridFileName", request.outputGridFileName);
    (void)ExtractStringField(text, "projLibPath", request.projLibPath);
    (void)ExtractStringField(text, "projDataPath", request.projDataPath);

    errorMessage.clear();
    return true;
}

static bool ValidateRequest(const MosaicRequest& request, MosaicResponse& response) {
    if (request.inputDir.empty() ||
        request.outputDir.empty() ||
        request.toiDate.empty() ||
        request.referenceBaseMapPath.empty()) {
        response.status = MosaicStatus::InvalidArgument;
        response.message = "缺少必需参数: inputDir/outputDir/toiDate/referenceBaseMapPath";
        return false;
    }

    if (request.bounds.minX >= request.bounds.maxX || request.bounds.minY >= request.bounds.maxY) {
        response.status = MosaicStatus::InvalidArgument;
        response.message = "地理范围非法: 需要 minX < maxX 且 minY < maxY";
        return false;
    }

    if (request.gridSize <= 0.0) {
        response.status = MosaicStatus::InvalidArgument;
        response.message = "gridSize 必须大于 0";
        return false;
    }

    return true;
}

MosaicResponse DefaultMosaicPipeline::Run(const MosaicRequest& request) {
    MosaicResponse response;
    if (!ValidateRequest(request, response)) {
        return response;
    }

    if (!fs::exists(request.inputDir)) {
        response.status = MosaicStatus::InputNotFound;
        response.message = "输入目录不存在: " + request.inputDir;
        return response;
    }

    if (!fs::exists(request.referenceBaseMapPath)) {
        response.status = MosaicStatus::InputNotFound;
        response.message = "参考底图不存在: " + request.referenceBaseMapPath;
        return response;
    }

    fs::create_directories(request.outputDir);

    GDALAllRegister();
    CPLSetConfigOption("GDAL_FILENAME_IS_UTF8", "NO");
    CPLSetConfigOption("GDAL_MAX_DATASET_POOL_SIZE", "1024");
    if (!request.projLibPath.empty()) {
        CPLSetConfigOption("PROJ_LIB", request.projLibPath.c_str());
    }
    if (!request.projDataPath.empty()) {
        CPLSetConfigOption("PROJ_DATA", request.projDataPath.c_str());
    }

    std::vector<std::string> imagePaths;
    for (const auto& entry : fs::directory_iterator(request.inputDir)) {
        if (entry.is_directory() && entry.path().string().find(".SAFE") != std::string::npos) {
            imagePaths.push_back(entry.path().string());
        }
    }
    response.discoveredSafeCount = static_cast<int>(imagePaths.size());

    std::vector<ImageMetadata> candidates;
    candidates.reserve(imagePaths.size());
    for (const auto& p : imagePaths) {
        ImageMetadata meta = MetadataExtractor::Extract(p);
        if (meta.footprint) {
            candidates.push_back(std::move(meta));
        }
    }
    response.validCandidateCount = static_cast<int>(candidates.size());

    if (candidates.empty()) {
        response.status = MosaicStatus::NoCandidateImages;
        response.message = "未提取到有效候选影像";
        return response;
    }

    AdaptiveGridManager gridManager(request.gridSize);
    if (!gridManager.GenerateGridsFromBounds(request.bounds.minX,
                                             request.bounds.maxX,
                                             request.bounds.minY,
                                             request.bounds.maxY)) {
        response.status = MosaicStatus::GridGenerationFailed;
        response.message = "网格生成失败";
        return response;
    }

    auto& grids = gridManager.GetMutableGrids();
    response.targetGridCount = 0;
    for (const auto& g : grids) {
        if (g.isTarget) {
            response.targetGridCount++;
        }
    }

    UcsTileSelection::RunSearch(grids, candidates, request.toiDate);

    response.coveredGridCount = 0;
    std::set<int> usedIdx;
    for (const auto& g : grids) {
        if (g.isTarget && g.isCovered && g.bestImageIdx >= 0) {
            response.coveredGridCount++;
            usedIdx.insert(g.bestImageIdx);
        }
    }
    response.usedImageCount = static_cast<int>(usedIdx.size());

    response.gridResultPath = (fs::path(request.outputDir) / request.outputGridFileName).string();
    (void)gridManager.ExportGridToShapefile(response.gridResultPath, candidates);

    response.mosaicPath = (fs::path(request.outputDir) / request.outputMosaicFileName).string();
    const bool mosaicOk = MosaicBuilder::Build(grids,
                                               candidates,
                                               response.mosaicPath,
                                               request.referenceBaseMapPath);
    if (!mosaicOk) {
        response.status = MosaicStatus::MosaicBuildFailed;
        response.message = "镶嵌构建失败";
        return response;
    }

    response.status = MosaicStatus::Ok;
    response.message = "处理完成";
    return response;
}

} // namespace RSPIP::Algorithm
