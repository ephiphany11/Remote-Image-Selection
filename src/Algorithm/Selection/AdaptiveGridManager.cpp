#include "Algorithm/Selection/AdaptiveGridManager.h"
#include "Util/SuperDebug.hpp"
#include <ogrsf_frmts.h>
#include <ogr_geometry.h>
#include <ogr_spatialref.h>
#include <set>
#include <algorithm>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

AdaptiveGridManager::AdaptiveGridManager(double gridPhysicalSize) : m_gridSize(gridPhysicalSize) {}

// 判断网格是否与目标区域相交
bool AdaptiveGridManager::IsGridInGeometry(const GridCell& grid, void* ogrGeometry) {
    OGRGeometry* targetGeom = static_cast<OGRGeometry*>(ogrGeometry);
    OGRLinearRing ring;
    ring.addPoint(grid.minX, grid.maxY); ring.addPoint(grid.maxX, grid.maxY);
    ring.addPoint(grid.maxX, grid.minY); ring.addPoint(grid.minX, grid.minY);
    ring.addPoint(grid.minX, grid.maxY);
    OGRPolygon gridPoly; gridPoly.addRing(&ring);
    return targetGeom->Intersects(&gridPoly);
}

bool AdaptiveGridManager::GenerateGridsFromBounds(double minX, double maxX, double minY, double maxY) {
    m_grids.clear();
    int targetCount = 0;
    for (double y = minY; y < maxY; y += m_gridSize) {
        for (double x = minX; x < maxX; x += m_gridSize) {
            GridCell cell;
            cell.id = (int)m_grids.size();
            cell.minX = x; cell.maxX = x + m_gridSize;
            cell.minY = y; cell.maxY = y + m_gridSize;
            cell.isCovered = false; cell.bestImageIdx = -1; cell.bestClearRatio = -1.0;
            
            cell.isTarget = true; 
            targetCount++;
            m_grids.push_back(cell);
        }
    }
    SuperDebug::Info("按经纬度范围铺设网格完成，共计 {} 个", targetCount);
    return true;
}

void AdaptiveGridManager::OptimizeSelection(const std::vector<ImageMetadata>& candidates) {
    for (auto& grid : m_grids) {
        if (!grid.isTarget) continue;
        
        OGRLinearRing ring;
        ring.addPoint(grid.minX, grid.maxY); ring.addPoint(grid.maxX, grid.maxY);
        ring.addPoint(grid.maxX, grid.minY); ring.addPoint(grid.minX, grid.minY);
        ring.addPoint(grid.minX, grid.maxY);
        OGRPolygon gridPoly; gridPoly.addRing(&ring);

        int bestIdx = -1;
        double highestLocalClear = -1.0;

        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& img = candidates[i];
            // 粗筛网格是否相交
            if (!img.footprint || !img.footprint->Intersects(&gridPoly)) continue;

            double currentLocalClear = 0.0;
            // 逆投影将经纬度网格投射到影像原生坐标系查询云掩膜
            if (!img.nativeProjWKT.empty()) {
                OGRSpatialReference gridSRS, imgSRS;
                gridSRS.importFromEPSG(4326);
                imgSRS.importFromWkt(img.nativeProjWKT.c_str());
                gridSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                imgSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

                OGRCoordinateTransformation* ct = OGRCreateCoordinateTransformation(&gridSRS, &imgSRS);
                if (ct) {
                    double x[4] = {grid.minX, grid.maxX, grid.maxX, grid.minX};
                    double y[4] = {grid.maxY, grid.maxY, grid.minY, grid.minY};
                    if (ct->Transform(4, x, y)) {
                        double uMinX = std::min({x[0], x[1], x[2], x[3]});
                        double uMaxX = std::max({x[0], x[1], x[2], x[3]});
                        double uMinY = std::min({y[0], y[1], y[2], y[3]});
                        double uMaxY = std::max({y[0], y[1], y[2], y[3]});
                        
                        // 【核心修复】：对接新的双指标覆盖率函数
                        auto coverage = img.mask.GetLocalCoverage(uMinX, uMaxX, uMinY, uMaxY);
                        
                        // 在粗筛阶段同样实施“物理黑边拦截”
                        if (coverage.first >= 0.99) {
                            currentLocalClear = coverage.second; // 物理覆盖合格，采用其晴空率
                        } else {
                            currentLocalClear = 0.0; // 物理覆盖不合格，直接判死刑，分数为0
                        }
                    }
                    OGRCoordinateTransformation::DestroyCT(ct);
                }
            } else { 
                currentLocalClear = img.score; 
            }

            if (currentLocalClear > highestLocalClear) {
                highestLocalClear = currentLocalClear;
                bestIdx = (int)i;
            }
        }
        
        if (bestIdx != -1 && highestLocalClear > 0.01) {
            grid.isCovered = true; grid.bestImageIdx = bestIdx; grid.bestClearRatio = highestLocalClear;
        }
    }
}

std::vector<std::string> AdaptiveGridManager::GetSelectedImages(const std::vector<ImageMetadata>& candidates) const {
    std::set<std::string> uniquePaths;
    for (const auto& grid : m_grids) {
        if (grid.isTarget && grid.isCovered && grid.bestImageIdx != -1) {
            uniquePaths.insert(candidates[grid.bestImageIdx].filePath);
        }
    }
    return std::vector<std::string>(uniquePaths.begin(), uniquePaths.end());
}

// 通用的底层导出逻辑，避免代码冗余
static bool InternalExport(const std::string& outPath, const char* driverName, const std::vector<GridCell>& grids, const std::vector<ImageMetadata>& candidates) {
    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName(driverName);
    if (!driver) return false;
    GDALDataset* ds = driver->Create(outPath.c_str(), 0, 0, 0, GDT_Unknown, nullptr);
    if (!ds) return false;

    OGRSpatialReference srs; srs.importFromEPSG(4326);
    OGRLayer* layer = ds->CreateLayer("GridSelection", &srs, wkbPolygon, nullptr);

    // Shapefile 字段名限制在 10 个字符以内
    OGRFieldDefn f1("GridID", OFTInteger); layer->CreateField(&f1);
    OGRFieldDefn f2("Covered", OFTInteger); layer->CreateField(&f2);
    OGRFieldDefn f3("Image", OFTString); layer->CreateField(&f3);
    OGRFieldDefn f4("Score", OFTReal); layer->CreateField(&f4);

    for (const auto& grid : grids) {
        if (!grid.isTarget) continue;
        
        OGRFeature* feat = OGRFeature::CreateFeature(layer->GetLayerDefn());
        feat->SetField("GridID", grid.id);
        feat->SetField("Covered", grid.isCovered ? 1 : 0);
        if (grid.bestImageIdx != -1) {
            feat->SetField("Image", candidates[grid.bestImageIdx].fileName.c_str());
            feat->SetField("Score", grid.bestClearRatio);
        }
        
        OGRLinearRing ring;
        ring.addPoint(grid.minX, grid.maxY); ring.addPoint(grid.maxX, grid.maxY);
        ring.addPoint(grid.maxX, grid.minY); ring.addPoint(grid.minX, grid.minY);
        ring.addPoint(grid.minX, grid.maxY);
        OGRPolygon poly; poly.addRing(&ring);
        feat->SetGeometry(&poly);
        
        layer->CreateFeature(feat);
        OGRFeature::DestroyFeature(feat);
    }
    GDALClose(ds);
    return true;
}

bool AdaptiveGridManager::ExportGridToGeoJSON(const std::string& outPath, const std::vector<ImageMetadata>& candidates) const {
    return InternalExport(outPath, "GeoJSON", m_grids, candidates);
}

bool AdaptiveGridManager::ExportGridToShapefile(const std::string& outPath, const std::vector<ImageMetadata>& candidates) const {
    return InternalExport(outPath, "ESRI Shapefile", m_grids, candidates);
}

}
}
}
