#include "Algorithm/Selection/MosaicBuilder.h"
#include "Algorithm/ColorBalance/TileColorBalancer.h"
#include "Util/SuperDebug.hpp"
#include <gdal_priv.h>
#include <gdal_utils.h>
#include <ogr_api.h>
#include <ogrsf_frmts.h>
#include <filesystem>
#include <map>
#include <system_error>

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
    
    std::map<int, std::vector<const GridCell*>> imageToGrids;
    for (const auto& g : grids) {
        if (g.isTarget && g.isCovered && g.bestImageIdx >= 0) {
            imageToGrids[g.bestImageIdx].push_back(&g);
        }
    }

    if (imageToGrids.empty()) return false;

    SuperDebug::Info("开始生成镶嵌切片，参与影像总数: {}...", imageToGrids.size());

    std::vector<std::string> tempMaskedTiffs;

    for (const auto& pair : imageToGrids) {
        int imgIdx = pair.first;
        const auto& gridList = pair.second;
        
        std::string tciPath = FindTciImage(candidates[imgIdx].filePath);
        if(tciPath.empty()) continue;

        std::string memVectorPath = "/vsimem/cutline_" + std::to_string(imgIdx) + ".geojson";
        GDALDriver* pMemDriver = GetGDALDriverManager()->GetDriverByName("GeoJSON");
        GDALDataset* pMemDS = pMemDriver->Create(memVectorPath.c_str(), 0, 0, 0, GDT_Unknown, nullptr);
        
        OGRSpatialReference srsWgs84;
        srsWgs84.importFromEPSG(4326);
        srsWgs84.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        OGRLayer* pLayer = pMemDS->CreateLayer("cutline", &srsWgs84, wkbPolygon, nullptr);

        for (const auto* g : gridList) {
            OGRFeature* poFeature = OGRFeature::CreateFeature(pLayer->GetLayerDefn());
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

        std::string tempPath = fs::path(outTiffPath).parent_path().string() + "/tmp_ori_" + std::to_string(imgIdx) + ".tif";
        GDALDatasetH hSrcDS = GDALOpen(tciPath.c_str(), GA_ReadOnly);

        const char* warpOpts[] = {
            "-t_srs", "EPSG:4326", "-tr", "0.0001", "0.0001", "-r", "near",
            "-srcnodata", "0 0 0", "-dstnodata", "0", "-cutline", memVectorPath.c_str(),
            "-crop_to_cutline", "-of", "GTiff", "-co", "COMPRESS=LZW", 
            "-wo", "NUM_THREADS=ALL_CPUS", nullptr
        };

        GDALWarpAppOptions* psWarpOpts = GDALWarpAppOptionsNew((char**)warpOpts, nullptr);
        GDALDatasetH hTempDS = GDALWarp(tempPath.c_str(), nullptr, 1, &hSrcDS, psWarpOpts, nullptr);

        GDALWarpAppOptionsFree(psWarpOpts);
        GDALClose(hSrcDS);
        VSIUnlink(memVectorPath.c_str()); 

        if (hTempDS) {
            GDALClose(hTempDS);
            
            // ==============================================================
            // 【核心注入】：执行局部匀色流水线
            // ==============================================================
            SuperDebug::Info(">> 正在对切片 {} 进行局部匀色...", imgIdx);
            std::string balancedPath = fs::path(outTiffPath).parent_path().string() + "/tmp_balanced_" + std::to_string(imgIdx) + ".tif";
            
            bool isBalanced = RSPIP::Algorithm::ColorBalance::TileColorBalancer::ProcessTile(tempPath, refBaseMapPath, balancedPath);

            if (isBalanced) {
                tempMaskedTiffs.push_back(balancedPath);
                fs::remove(tempPath);
            } else {
                SuperDebug::Warn(">> 切片 {} 匀色失败，降级使用原始色彩。", imgIdx);
                tempMaskedTiffs.push_back(tempPath);
            }
            // ==============================================================
        }
    }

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
