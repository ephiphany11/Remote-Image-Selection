#include "Algorithm/Selection/UcsTileSelection.h"
#include "Util/SuperDebug.hpp"
#include <ogr_geometry.h>
#include <ogr_spatialref.h>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <set>
#include <map>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

int UcsTileSelection::CalculateDaysDiff(const std::string& date1, const std::string& date2) {
    if (date1.length() < 8 || date2.length() < 8) return 9999;
    
    auto parse_date = [](const std::string& s) {
        int y = std::stoi(s.substr(0, 4));
        unsigned m = std::stoi(s.substr(4, 2));
        unsigned d = std::stoi(s.substr(6, 2));
        return std::chrono::sys_days{std::chrono::year(y)/std::chrono::month(m)/std::chrono::day(d)};
    };

    try {
        auto d1 = parse_date(date1);
        auto d2 = parse_date(date2);
        return std::abs((d1 - d2).count());
    } catch (...) {
        return 9999;
    }
}

void UcsTileSelection::RunSearch(std::vector<GridCell>& grids, 
                                 const std::vector<ImageMetadata>& candidates, 
                                 const std::string& toiDate) {
    int totalTargetGrids = 0;
    for (const auto& g : grids) if (g.isTarget) totalTargetGrids++;

    SuperDebug::Info("启动顾及空间相关性的 MRF 寻优引擎, 目标时间: {}, 待覆盖网格: {}", toiDate, totalTargetGrids);

    const double w_time = 1.0;     
    const double w_cloud = 50.0;   
    const double w_grad = 10.0;    
    const double w_ent = 10.0;     
    // 【核心改动】：下调空间权重，宁可留点拼缝，也要保住清晰度
    const double w_spatial = 30.0; 

    auto calcLocalClear = [](const GridCell& grid, const ImageMetadata& img) -> double {
        if (img.nativeProjWKT.empty()) return img.score;
        
        OGRSpatialReference gridSRS, imgSRS;
        gridSRS.importFromEPSG(4326);
        imgSRS.importFromWkt(img.nativeProjWKT.c_str());
        gridSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        imgSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

        OGRCoordinateTransformation* ct = OGRCreateCoordinateTransformation(&gridSRS, &imgSRS);
        double localClear = 0.0;
        if (ct) {
            double x[4] = {grid.minX, grid.maxX, grid.maxX, grid.minX};
            double y[4] = {grid.maxY, grid.maxY, grid.minY, grid.minY};
            if (ct->Transform(4, x, y)) {
                double uMinX = std::min({x[0], x[1], x[2], x[3]});
                double uMaxX = std::max({x[0], x[1], x[2], x[3]});
                double uMinY = std::min({y[0], y[1], y[2], y[3]});
                double uMaxY = std::max({y[0], y[1], y[2], y[3]});
                localClear = img.mask.GetLocalClearRatio(uMinX, uMaxX, uMinY, uMaxY);
            }
            OGRCoordinateTransformation::DestroyCT(ct);
        }
        return localClear;
    };

    auto computeLocalCost = [&](const ImageMetadata& img, double localClear) -> double {
        int daysDiff = CalculateDaysDiff(img.dateStr, toiDate);
        return (daysDiff * w_time) + 
               ((1.0 - localClear) * w_cloud) - 
               (img.averageGradient * w_grad) - 
               (img.entropy * w_ent);
    };

    auto createGridPoly = [](const GridCell& grid) {
        OGRLinearRing ring;
        ring.addPoint(grid.minX, grid.maxY); ring.addPoint(grid.maxX, grid.maxY);
        ring.addPoint(grid.maxX, grid.minY); ring.addPoint(grid.minX, grid.minY);
        ring.addPoint(grid.minX, grid.maxY);
        OGRPolygon* poly = new OGRPolygon(); 
        poly->addRing(&ring);
        return poly;
    };

    std::vector<std::vector<int>> adjacencyList(grids.size());
    const double eps = 1e-4; 
    for (size_t i = 0; i < grids.size(); ++i) {
        if (!grids[i].isTarget) continue;
        for (size_t j = i + 1; j < grids.size(); ++j) {
            if (!grids[j].isTarget) continue;
            
            bool touchX = std::abs(grids[i].maxX - grids[j].minX) < eps || std::abs(grids[i].minX - grids[j].maxX) < eps;
            bool overlapY = (grids[i].minY < grids[j].maxY - eps) && (grids[i].maxY > grids[j].minY + eps);
            bool touchY = std::abs(grids[i].maxY - grids[j].minY) < eps || std::abs(grids[i].minY - grids[j].maxY) < eps;
            bool overlapX = (grids[i].minX < grids[j].maxX - eps) && (grids[i].maxX > grids[i].minX + eps);

            if ((touchX && overlapY) || (touchY && overlapX)) {
                adjacencyList[i].push_back(j);
                adjacencyList[j].push_back(i);
            }
        }
    }

    int coveredCount = 0;

    for (auto& grid : grids) {
        if (!grid.isTarget) continue;

        OGRPolygon* gridPoly = createGridPoly(grid);
        int bestImgIdx = -1;
        double minCost = 1e15; 
        double bestLocalClear = 0.0;

        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& img = candidates[i];
            if (!img.footprint || !img.footprint->Intersects(gridPoly)) continue;

            double localClear = calcLocalClear(grid, img);
            if (localClear < 0.98) continue; 

            double cost = computeLocalCost(img, localClear);
            if (cost < minCost) {
                minCost = cost;
                bestImgIdx = (int)i;
                bestLocalClear = localClear;
            }
        }
        delete gridPoly;

        if (bestImgIdx != -1) {
            grid.isCovered = true;
            grid.bestImageIdx = bestImgIdx;
            grid.bestClearRatio = bestLocalClear;
            coveredCount++;
        }
    }

    const int max_mrf_iterations = 3; 
    for (int iter = 0; iter < max_mrf_iterations; ++iter) {
        int changedCount = 0;
        
        std::vector<int> currentAssignments(grids.size(), -1);
        for(size_t i = 0; i < grids.size(); ++i) {
            if(grids[i].isCovered) currentAssignments[i] = grids[i].bestImageIdx;
        }

        for (size_t i = 0; i < grids.size(); ++i) {
            if (!grids[i].isTarget || !grids[i].isCovered) continue;

            int currentImgIdx = currentAssignments[i];
            std::string currentDate = candidates[currentImgIdx].dateStr;

            std::set<int> neighborCandidateIndices;
            for (int nIdx : adjacencyList[i]) {
                if (currentAssignments[nIdx] != -1) {
                    neighborCandidateIndices.insert(currentAssignments[nIdx]);
                }
            }
            
            if (neighborCandidateIndices.empty()) continue;
            bool allSame = true;
            for (int idx : neighborCandidateIndices) {
                if (candidates[idx].dateStr != currentDate) { allSame = false; break; }
            }
            if (allSame) continue;

            neighborCandidateIndices.insert(currentImgIdx); 
            
            double bestTotalCost = 1e15;
            int bestCandIdx = currentImgIdx;
            double bestCandClear = grids[i].bestClearRatio;

            OGRPolygon* gridPoly = createGridPoly(grids[i]);

            for (int candIdx : neighborCandidateIndices) {
                const auto& img = candidates[candIdx];
                if (!img.footprint || !img.footprint->Intersects(gridPoly)) continue;

                double localClear = calcLocalClear(grids[i], img);
                // 【核心改动】：坚守清晰度底线，绝不接纳低于 90% 晴空率的劣质影像
                if (localClear < 0.9) continue; 

                double localCost = computeLocalCost(img, localClear);
                
                double spatialPenalty = 0.0;
                for (int nIdx : adjacencyList[i]) {
                    if (currentAssignments[nIdx] != -1) {
                        if (candidates[currentAssignments[nIdx]].dateStr != img.dateStr) {
                            spatialPenalty += w_spatial; 
                        }
                    }
                }

                double totalCost = localCost + spatialPenalty;
                if (totalCost < bestTotalCost) {
                    bestTotalCost = totalCost;
                    bestCandIdx = candIdx;
                    bestCandClear = localClear;
                }
            }
            delete gridPoly;

            if (bestCandIdx != currentImgIdx) {
                grids[i].bestImageIdx = bestCandIdx;
                grids[i].bestClearRatio = bestCandClear;
                changedCount++;
            }
        }
        if (changedCount == 0) break; 
    }

    int fallbackCount = 0;
    for (auto& grid : grids) {
        if (!grid.isTarget || grid.isCovered) continue; 

        int bestImgIdx = -1;
        double maxClear = -1.0;
        OGRPolygon* gridPoly = createGridPoly(grid);

        for (size_t i = 0; i < candidates.size(); ++i) {
            const auto& img = candidates[i];
            if (!img.footprint || !img.footprint->Intersects(gridPoly)) continue;

            double localClear = calcLocalClear(grid, img);
            if (localClear > 0.01 && localClear > maxClear) {
                maxClear = localClear;
                bestImgIdx = (int)i;
            }
        }
        delete gridPoly;

        if (bestImgIdx != -1) {
            grid.isCovered = true;
            grid.bestImageIdx = bestImgIdx;
            grid.bestClearRatio = maxClear;
            fallbackCount++;
        }
    }
    int stackTriggerCount = 0;

    for (auto& grid : grids) {
        if (!grid.isTarget || !grid.isCovered) continue;

        // 极速通道 (Fast Path)：如果顶层影像覆盖率已经达到 99%，直接跳过，保持单图层
        if (grid.bestClearRatio >= 0.95) continue;

        // 堆叠通道 (Fallback Path)：主影像覆盖不足，寻找备用影像打底
        stackTriggerCount++;
        OGRPolygon* gridPoly = createGridPoly(grid);
        std::vector<std::pair<int, double>> bgCandidates;

        // 遍历所有候选影像，找出能覆盖该网格的其他影像
        for (size_t i = 0; i < candidates.size(); ++i) {
            if ((int)i == grid.bestImageIdx) continue; // 排除已经在顶层的自己

            const auto& img = candidates[i];
            if (!img.footprint || !img.footprint->Intersects(gridPoly)) continue;

            double localClear = calcLocalClear(grid, img);
            
            // 门槛：作为底层补洞的影像，必须有一定有效面积，太低了徒增 IO 开销
            if (localClear > 0.4) {
                bgCandidates.push_back({(int)i, localClear});
            }
        }
        delete gridPoly;

        // 贪心排序：对于补洞影像，时间一致性不重要了，纯看能提供多大的覆盖面积
        std::sort(bgCandidates.begin(), bgCandidates.end(), 
            [](const std::pair<int, double>& a, const std::pair<int, double>& b){
                return a.second > b.second; // 降序
            });

        // 抽取候选影像填入背景队列
        double estimatedCoverage = grid.bestClearRatio;
        for (const auto& bg : bgCandidates) {
            if (estimatedCoverage >= 1.0) break; 
            
            grid.backgroundIndices.push_back(bg.first);
            estimatedCoverage += (bg.second * 0.5); 

            // 工程硬约束：不管洞有没有补完，背景最多只允许垫 2 层，加上顶层一共 3 层。
            // 绝不能无休止地加图层，否则 VRT 解析会把内存跑崩
            if (grid.backgroundIndices.size() >= 2) break; 
        }
    }

    SuperDebug::Info("补洞策略执行完毕，触发多图层堆叠的网格数: {}", stackTriggerCount);
}

}
}
}