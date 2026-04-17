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
    if (p.has_parent_path() && !fs::exists(p.parent_path())) {
        fs::create_directories(p.parent_path());
    }
    if (fs::exists(p)) {
        std::error_code ec;
        fs::remove(p, ec); 
    }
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

bool MosaicBuilder::Build(const std::vector<GridCell>& grids, 
                          const std::vector<ImageMetadata>& candidates, 
                          const std::string& outTiffPath,
                          const std::string& refBaseMapPath) {
    
    // 1. 筛选出真正参与镶嵌的影像及其对应的网格集合
    std::map<int, std::vector<const GridCell*>> imageToGrids;
    for (const auto& g : grids) {
        if (g.isTarget && g.isCovered && g.bestImageIdx >= 0) {
            imageToGrids[g.bestImageIdx].push_back(&g);
        }
    }

    if (imageToGrids.empty()) return false;

    SuperDebug::Info("开始生成镶嵌切片，参与影像总数: {}...", imageToGrids.size());

    // 提前获取参考底图的地理范围 (EPSG:4326)
    GDALDatasetH hRefDS = GDALOpen(refBaseMapPath.c_str(), GA_ReadOnly);
    if (!hRefDS) {
        SuperDebug::Error("无法打开参考底图，程序终止!");
        return false;
    }
    double refGeo[6];
    GDALGetGeoTransform(hRefDS, refGeo);
    double refMinX = refGeo[0];
    double refMaxY = refGeo[3];
    double refMaxX = refMinX + refGeo[1] * GDALGetRasterXSize(hRefDS);
    double refMinY = refMaxY + refGeo[5] * GDALGetRasterYSize(hRefDS); 
    GDALClose(hRefDS);

    std::vector<std::string> tempMaskedTiffs;

  for (const auto& pair : imageToGrids) {
            int imgIdx = pair.first;
            const auto& gridList = pair.second;
            
            std::string tciPath = FindTciImage(candidates[imgIdx].filePath);
            if(tciPath.empty()) continue;

            // ==============================================================
            // 步骤 1: 构造精确的多边形掩膜 (保护统计特征的绝对防线)
            // ==============================================================
            std::string memVectorPath = "/vsimem/cutline_" + std::to_string(imgIdx) + ".geojson";
            GDALDriver* pMemDriver = GetGDALDriverManager()->GetDriverByName("GeoJSON");
            GDALDataset* pMemDS = pMemDriver->Create(memVectorPath.c_str(), 0, 0, 0, GDT_Unknown, nullptr);
            
            OGRSpatialReference srsWgs84;
            srsWgs84.importFromEPSG(4326);
            srsWgs84.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
            OGRLayer* pLayer = pMemDS->CreateLayer("cutline", &srsWgs84, wkbPolygon, nullptr);

            for (const auto* g : gridList) {
                OGRFeature* poFeature = OGRFeature::CreateFeature(pLayer->GetLayerDefn());
                
                // 恢复 0.005 的微小重叠区，坚决不盲目扩大
                double expand = 0.005; 
                OGRLinearRing ring;
                ring.addPoint(g->minX - expand, g->maxY + expand);
                ring.addPoint(g->maxX + expand, g->maxY + expand);
                ring.addPoint(g->maxX + expand, g->minY - expand);
                ring.addPoint(g->minX - expand, g->minY - expand);
                ring.addPoint(g->minX - expand, g->maxY + expand);
                
                OGRPolygon poly; 
                poly.addRing(&ring);
                poFeature->SetGeometry(&poly);
                (void)pLayer->CreateFeature(poFeature);
                OGRFeature::DestroyFeature(poFeature);
            }
            GDALClose(pMemDS);

            // ==============================================================
            // 步骤 2: 利用 Cutline 进行物理抠图，将无效区域设为 NoData (0)
            // ==============================================================
            std::string tempMaskedPath = fs::path(outTiffPath).parent_path().string() + "/tmp_masked_" + std::to_string(imgIdx) + ".tif";
            GDALDatasetH hSrcDS = GDALOpen(tciPath.c_str(), GA_ReadOnly);

            const char* warpOptsCut[] = {
                "-cutline", memVectorPath.c_str(), "-crop_to_cutline",
                "-t_srs", "EPSG:4326", "-tr", "0.0001", "0.0001", "-r", "near",
                "-srcnodata", "0 0 0", "-dstnodata", "0",
                "-of", "GTiff", "-co", "COMPRESS=LZW",
                "-wo", "NUM_THREADS=ALL_CPUS", nullptr
            };

            GDALWarpAppOptions* psWarpOptsCut = GDALWarpAppOptionsNew((char**)warpOptsCut, nullptr);
            GDALDatasetH hMaskedDS = GDALWarp(tempMaskedPath.c_str(), nullptr, 1, &hSrcDS, psWarpOptsCut, nullptr);
            GDALWarpAppOptionsFree(psWarpOptsCut);
            GDALClose(hSrcDS);
            if (hMaskedDS) GDALClose(hMaskedDS);

            // ==============================================================
            // 步骤 3: 将纯净的网格送入匀色算法
            // ==============================================================
            SuperDebug::Info(">> 正在对纯净切片 {} 进行匀色...", imgIdx);
            std::string finalBalancedPath = fs::path(outTiffPath).parent_path().string() + "/tmp_final_" + std::to_string(imgIdx) + ".tif";
            
            bool isBalanced = RSPIP::Algorithm::ColorBalance::TileColorBalancer::ProcessTile(tempMaskedPath, refBaseMapPath, finalBalancedPath);
            
            if (isBalanced) {
                tempMaskedTiffs.push_back(finalBalancedPath);
            } else {
                SuperDebug::Warn(">> 切片 {} 匀色失败，保留原始裁剪色彩。", imgIdx);
                tempMaskedTiffs.push_back(tempMaskedPath);
            }

            // 清理临时文件
            VSIUnlink(memVectorPath.c_str()); 
            if (isBalanced) {
                std::error_code ec;
                fs::remove(tempMaskedPath, ec);
            }
        }

    // ==============================================================
    // 步骤 F: 最终合并所有处理完的网格切片
    // ==============================================================
    SuperDebug::Info("生成最终大图...");
    std::string finalOutPath = GetSafeOutputPath(outTiffPath);
    std::vector<GDALDatasetH> tempDSs;
    for (const auto& t : tempMaskedTiffs) tempDSs.push_back(GDALOpen(t.c_str(), GA_ReadOnly));

    const char* finalWarpOpts[] = {
        "-t_srs", "EPSG:4326", "-of", "GTiff", "-co", "COMPRESS=LZW", "-co", "BIGTIFF=YES",
        "-wo", "NUM_THREADS=ALL_CPUS", nullptr
    };

    GDALWarpAppOptions* psFinalOpts = GDALWarpAppOptionsNew((char**)finalWarpOpts, nullptr);
    GDALDatasetH hFinalDS = GDALWarp(finalOutPath.c_str(), nullptr, (int)tempDSs.size(), tempDSs.data(), psFinalOpts, nullptr);

    GDALWarpAppOptionsFree(psFinalOpts);
    for (auto ds : tempDSs) GDALClose(ds);
    for (const auto& t : tempMaskedTiffs) fs::remove(t);

    if (hFinalDS) {
        GDALClose(hFinalDS);
        SuperDebug::Info("镶嵌大图保存成功: {}", finalOutPath);
        return true;
    }
    return false;
}

}