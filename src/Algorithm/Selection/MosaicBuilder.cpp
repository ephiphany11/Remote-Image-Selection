#include "Algorithm/Selection/MosaicBuilder.h"
#include "Algorithm/ColorBalance/TileColorBalancer.h"
#include "Util/SuperDebug.hpp"
#include <gdal_priv.h>
#include <gdal_utils.h>
#include <ogr_api.h>
#include <ogrsf_frmts.h>
#include <ogr_spatialref.h>
#include <filesystem>
#include <map>
#include <system_error>
#include <algorithm>

namespace fs = std::filesystem;

namespace RSPIP::Algorithm::Selection {

static std::string GetSafeOutputPath(const std::string& desiredPath) {
    fs::path p(desiredPath);
    if (p.has_parent_path() && !fs::exists(p.parent_path())) fs::create_directories(p.parent_path());
    if (fs::exists(p)) { std::error_code ec; fs::remove(p, ec); }
    return desiredPath;
}

static std::string FindTciImage(const std::string& safeOrXmlPath) {
    std::string rootPath = safeOrXmlPath;
    size_t xmlPos = rootPath.find("MTD_");
    if (xmlPos != std::string::npos) rootPath = rootPath.substr(0, xmlPos);
    try {
        for (const auto& entry : fs::recursive_directory_iterator(rootPath)) {
            std::string path = entry.path().string();
            if (path.find("_TCI_10m.jp2") != std::string::npos || path.find("_TCI_10m.tif") != std::string::npos) {
                return path;
            }
        }
    } catch (...) {}
    return "";
}

// ==============================================================================
// 新增：基于 GDAL VRT 的极速无缝硬拼
// 底层逻辑：将所有严格切好的无交集瓦片组装成虚拟数据集，一次性快速写入大 TIFF
// ==============================================================================
bool MosaicBuilder::DirectMosaic(const std::vector<std::string>& tileTiffs, const std::string& outTiffPath) {
    if (tileTiffs.empty()) return false;
    
    std::string vrtPath = fs::path(outTiffPath).parent_path().string() + "/mosaic_temp.vrt";
    
    char** papszInputFiles = nullptr;
    for (const auto& tiff : tileTiffs) {
        papszInputFiles = CSLAddString(papszInputFiles, tiff.c_str());
    }

    // 设置 VRT 参数：将 NoData (0) 设为透明，避免黑色背景互相遮挡
    const char* vrtOpts[] = {"-srcnodata", "0 0 0", "-vrtnodata", "0 0 0", nullptr};
    GDALBuildVRTOptions* psOptions = GDALBuildVRTOptionsNew((char**)vrtOpts, nullptr);
    
    GDALDatasetH hVRT = GDALBuildVRT(vrtPath.c_str(), tileTiffs.size(), nullptr, papszInputFiles, psOptions, nullptr);
    
    GDALBuildVRTOptionsFree(psOptions);
    CSLDestroy(papszInputFiles);

    if (!hVRT) return false;

    // 利用 CreateCopy 将 VRT 物理渲染为最终的 TIFF，速度远超手写 RasterIO 循环
    GDALDriverH hDriver = GDALGetDriverByName("GTiff");
    char** pCreateOptions = nullptr;
    pCreateOptions = CSLSetNameValue(pCreateOptions, "COMPRESS", "LZW");
    pCreateOptions = CSLSetNameValue(pCreateOptions, "BIGTIFF", "YES");
    pCreateOptions = CSLSetNameValue(pCreateOptions, "TILED", "YES");

    GDALDatasetH hOutDS = GDALCreateCopy(hDriver, outTiffPath.c_str(), hVRT, FALSE, pCreateOptions, nullptr, nullptr);
    
    GDALClose(hVRT);
    if (hOutDS) GDALClose(hOutDS);
    CSLDestroy(pCreateOptions);

    fs::remove(vrtPath);
    return hOutDS != nullptr;
}

// ==============================================================================
// 主调度函数改造：引入 二次 Warp 严格裁剪逻辑与多层透视补洞
// ==============================================================================
bool MosaicBuilder::Build(const std::vector<GridCell>& grids, 
                          const std::vector<ImageMetadata>& candidates, 
                          const std::string& outTiffPath,
                          const std::string& refBaseMapPath) {
    
    std::map<int, std::vector<const GridCell*>> primaryImageToGrids;
    std::map<int, std::vector<const GridCell*>> backgroundImageToGrids;

    // 1. 遍历网格，将主图和备胎图分别归档
    for (const auto& g : grids) {
        if (g.isTarget && g.isCovered) {
            // 归档主图
            if (g.bestImageIdx >= 0) {
                primaryImageToGrids[g.bestImageIdx].push_back(&g);
            }
            // 归档备胎图
            for (int bgIdx : g.backgroundIndices) {
                backgroundImageToGrids[bgIdx].push_back(&g);
            }
        }
    }

    if (primaryImageToGrids.empty()) return false;
    std::vector<std::string> finalStrictTiffs; // 存放最终严格裁剪后的瓦片路径

    // ==========================================================================
    // 【核心改造】：使用 Lambda 表达式封装重复的抠图和匀色逻辑
    //  注意捕获外部变量：candidates, outTiffPath, refBaseMapPath, finalStrictTiffs
    // ==========================================================================
    auto ProcessBatch = [&](const std::map<int, std::vector<const GridCell*>>& imageMap, const std::string& batchName) {
        if (imageMap.empty()) return;
        SuperDebug::Info(">> 开始处理 [{}] 切片，涉及影像数: {}", batchName, imageMap.size());

        for (const auto& pair : imageMap) {
            int imgIdx = pair.first;
            const auto& gridList = pair.second;
            
            std::string tciPath = FindTciImage(candidates[imgIdx].filePath);
            if(tciPath.empty()) continue;

            // ---------------------------------------------------------
            // 步骤 1: 构造两套 GeoJSON 内存矢量 (Expand带缓冲 vs Strict无缓冲)
            // ---------------------------------------------------------
            std::string memExpandPath = "/vsimem/cutline_expand_" + std::to_string(imgIdx) + ".geojson";
            std::string memStrictPath = "/vsimem/cutline_strict_" + std::to_string(imgIdx) + ".geojson";
            
            GDALDriver* pMemDriver = GetGDALDriverManager()->GetDriverByName("GeoJSON");
            GDALDataset* pExpandDS = pMemDriver->Create(memExpandPath.c_str(), 0, 0, 0, GDT_Unknown, nullptr);
            GDALDataset* pStrictDS = pMemDriver->Create(memStrictPath.c_str(), 0, 0, 0, GDT_Unknown, nullptr);
            
            OGRSpatialReference srsWgs84;
            srsWgs84.importFromEPSG(4326);
            srsWgs84.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
            
            OGRLayer* pLayerExpand = pExpandDS->CreateLayer("cutline_expand", &srsWgs84, wkbPolygon, nullptr);
            OGRLayer* pLayerStrict = pStrictDS->CreateLayer("cutline_strict", &srsWgs84, wkbPolygon, nullptr);

            for (const auto* g : gridList) {
                // [带缓冲区的多边形 (用于匀色滤波)]
                double expand = 0.025; 
                OGRFeature* featExpand = OGRFeature::CreateFeature(pLayerExpand->GetLayerDefn());
                OGRLinearRing ringExpand;
                ringExpand.addPoint(g->minX - expand, g->maxY + expand);
                ringExpand.addPoint(g->maxX + expand, g->maxY + expand);
                ringExpand.addPoint(g->maxX + expand, g->minY - expand);
                ringExpand.addPoint(g->minX - expand, g->minY - expand);
                ringExpand.addPoint(g->minX - expand, g->maxY + expand);
                OGRPolygon polyExpand; polyExpand.addRing(&ringExpand);
                featExpand->SetGeometry(&polyExpand);
                pLayerExpand->CreateFeature(featExpand);
                OGRFeature::DestroyFeature(featExpand);

                // [无缓冲区的严格多边形 (用于最终切掉畸变边)]
                OGRFeature* featStrict = OGRFeature::CreateFeature(pLayerStrict->GetLayerDefn());
                OGRLinearRing ringStrict;
                ringStrict.addPoint(g->minX, g->maxY);
                ringStrict.addPoint(g->maxX, g->maxY);
                ringStrict.addPoint(g->maxX, g->minY);
                ringStrict.addPoint(g->minX, g->minY);
                ringStrict.addPoint(g->minX, g->maxY);
                OGRPolygon polyStrict; polyStrict.addRing(&ringStrict);
                featStrict->SetGeometry(&polyStrict);
                pLayerStrict->CreateFeature(featStrict);
                OGRFeature::DestroyFeature(featStrict);
            }
            GDALClose(pExpandDS);
            GDALClose(pStrictDS);

            // ---------------------------------------------------------
            // 步骤 2: 第一次 Warp 抠图 (带缓冲区 Expand)
            // ---------------------------------------------------------
            std::string tempExpandTiff = fs::path(outTiffPath).parent_path().string() + "/tmp_expand_" + std::to_string(imgIdx) + ".tif";
            GDALDatasetH hSrcDS = GDALOpen(tciPath.c_str(), GA_ReadOnly);

            const char* warpOptsExpand[] = {
                "-cutline", memExpandPath.c_str(), "-crop_to_cutline", 
                "-t_srs", "EPSG:4326", "-tr", "0.0001", "0.0001", "-tap", "-r", "near",
                "-srcnodata", "0 0 0", "-dstnodata", "0 0 0",
                "-of", "GTiff", "-co", "COMPRESS=LZW",
                "-wo", "NUM_THREADS=ALL_CPUS", nullptr
            };
            GDALWarpAppOptions* psWarpOptsExpand = GDALWarpAppOptionsNew((char**)warpOptsExpand, nullptr);
            GDALDatasetH hExpandDS = GDALWarp(tempExpandTiff.c_str(), nullptr, 1, &hSrcDS, psWarpOptsExpand, nullptr);
            GDALWarpAppOptionsFree(psWarpOptsExpand);
            GDALClose(hSrcDS);
            if (hExpandDS) GDALClose(hExpandDS);

            // ---------------------------------------------------------
            // 步骤 3: 匀色算法 (在这个带缓冲区的 TIFF 上进行)
            // ---------------------------------------------------------
            SuperDebug::Info(">> 正在对源影像 {} 覆盖的网格区进行匀色...", imgIdx);
            std::string balancedExpandTiff = fs::path(outTiffPath).parent_path().string() + "/tmp_balanced_" + std::to_string(imgIdx) + ".tif";
            
            bool isBalanced = RSPIP::Algorithm::ColorBalance::TileColorBalancer::ProcessTile(tempExpandTiff, refBaseMapPath, balancedExpandTiff);
            std::string pathForStrictWarp = isBalanced ? balancedExpandTiff : tempExpandTiff;

            // ---------------------------------------------------------
            // 步骤 4: 第二次 Warp 抠图 (严格裁剪，把带有滤波畸变的缓冲区切掉)
            // ---------------------------------------------------------
            std::string finalStrictTiff = fs::path(outTiffPath).parent_path().string() + "/tmp_strict_" + std::to_string(imgIdx) + ".tif";
            
            GDALDatasetH hBalancedDS = GDALOpen(pathForStrictWarp.c_str(), GA_ReadOnly);
            const char* warpOptsStrict[] = {
                "-cutline", memStrictPath.c_str(), "-crop_to_cutline", 
                "-tr", "0.0001", "0.0001", "-tap",
                "-srcnodata", "0 0 0", "-dstnodata", "0 0 0",
                "-of", "GTiff", "-co", "COMPRESS=LZW",
                "-wo", "NUM_THREADS=ALL_CPUS", nullptr
            };
            GDALWarpAppOptions* psWarpOptsStrict = GDALWarpAppOptionsNew((char**)warpOptsStrict, nullptr);
            GDALDatasetH hStrictDS = GDALWarp(finalStrictTiff.c_str(), nullptr, 1, &hBalancedDS, psWarpOptsStrict, nullptr);
            GDALWarpAppOptionsFree(psWarpOptsStrict);
            
            if (hBalancedDS) GDALClose(hBalancedDS);
            if (hStrictDS) GDALClose(hStrictDS);

            // 【关键点】：将生成的切片路径加入队列
            finalStrictTiffs.push_back(finalStrictTiff);

            // ---------------------------------------------------------
            // 步骤 5: 销毁当前循环的中间缓冲文件
            // ---------------------------------------------------------
            VSIUnlink(memExpandPath.c_str()); 
            VSIUnlink(memStrictPath.c_str());
            std::error_code ec;
            fs::remove(tempExpandTiff, ec);
            if (isBalanced) fs::remove(balancedExpandTiff, ec);
        }
    }; 

    ProcessBatch(backgroundImageToGrids, "底层备胎影像");
    ProcessBatch(primaryImageToGrids, "顶层主选影像");


    // ---------------------------------------------------------
    // 步骤 F: 最终组装 (无缝覆盖拼图)
    // ---------------------------------------------------------
    SuperDebug::Info("开始生成最终大图 (基于 GDAL VRT 的无缝硬拼)...");
    std::string finalOutPath = GetSafeOutputPath(outTiffPath);
    
    // 直接用 VRT 进行组装，替代原先沉重的羽化代码
    bool isSuccess = DirectMosaic(finalStrictTiffs, finalOutPath);

    // 清理最终严格裁剪的中间瓦片
    for (const auto& t : finalStrictTiffs) { fs::remove(t); }

    if (isSuccess) SuperDebug::Info("镶嵌大图保存成功: {}", finalOutPath);
    return isSuccess;
}

} 