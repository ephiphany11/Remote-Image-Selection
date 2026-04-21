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
#include <opencv2/opencv.hpp>

namespace fs = std::filesystem;

namespace RSPIP::Algorithm::Selection {

// 恢复辅助函数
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

<<<<<<< HEAD
// 缓存每张图的句柄和相对于底图的物理像素位置
struct TileMeta {
    GDALDatasetH ds;
    GDALDatasetH weightDs;
    int pixelOffsetX;
    int pixelOffsetY;
    int width;
    int height;
};
bool MosaicBuilder::GenerateWeightMap(const std::string& inputTiff, const std::string& outputWeightTiff) {
    GDALDatasetH hSrc = GDALOpen(inputTiff.c_str(), GA_ReadOnly);
    if (!hSrc) return false;

    int w = GDALGetRasterXSize(hSrc);
    int h = GDALGetRasterYSize(hSrc);

    // 1. 读取有效区域掩码 (任何有数据的像素设为 255，NoData 边缘设为 0)
    cv::Mat mask(h, w, CV_8UC1, cv::Scalar(0));
    for (int b = 1; b <= 3; ++b) {
        GDALRasterBandH hBand = GDALGetRasterBand(hSrc, b);
        if (hBand) {
            cv::Mat bandMat(h, w, CV_8UC1);
            GDALRasterIO(hBand, GF_Read, 0, 0, w, h, bandMat.data, w, h, GDT_Byte, 0, 0);
            cv::bitwise_or(mask, bandMat > 0, mask);
        }
    }

    // 2. 计算距离变换 (算出每个有效像素到最近的黑色边缘的物理距离)
    cv::Mat dist;
    cv::distanceTransform(mask, dist, cv::DIST_L2, 3);

    // 3. 将距离归一化为 0.0 ~ 1.0 的浮点型渐变权重
    double minVal, maxVal;
    cv::minMaxLoc(dist, &minVal, &maxVal);
    if (maxVal > 0.0) {
        dist.convertTo(dist, CV_32FC1, 1.0 / maxVal);
    } else {
        dist.setTo(0.0f);
    }

    // 4. 保存为单波段的 Float32 权重图，交由后续的镶嵌逻辑使用
    GDALDriverH hDriver = GDALGetDriverByName("GTiff");
    char** pOptions = NULL;
    pOptions = CSLSetNameValue(pOptions, "COMPRESS", "LZW");
    GDALDatasetH hDst = GDALCreate(hDriver, outputWeightTiff.c_str(), w, h, 1, GDT_Float32, pOptions);
    
    double gt[6];
    if (GDALGetGeoTransform(hSrc, gt) == CE_None) GDALSetGeoTransform(hDst, gt);
    GDALSetProjection(hDst, GDALGetProjectionRef(hSrc));

    GDALRasterBandH hOutBand = GDALGetRasterBand(hDst, 1);
    GDALRasterIO(hOutBand, GF_Write, 0, 0, w, h, dist.data, w, h, GDT_Float32, 0, 0);

    GDALClose(hDst);
    GDALClose(hSrc);
    CSLDestroy(pOptions);

    return true;
}
=======
struct TileExtent {
    double minX, minY, maxX, maxY;
};
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357

bool MosaicBuilder::DistanceWeightedBlend(const std::vector<std::string>& tileTiffs,
                                          const std::vector<std::string>& weightTiffs,
                                          const std::string& outTiffPath,
                                          double minX, double minY, double maxX, double maxY) {
    double resX = 0.0001, resY = 0.0001;
    int totalWidth = static_cast<int>(std::round((maxX - minX) / resX));
    int totalHeight = static_cast<int>(std::round((maxY - minY) / resY));
<<<<<<< HEAD

    std::vector<TileMeta> tileMetas;

    // 【核心优化 1】：只做一次 GeoTransform 转换，将浮点坐标固化为整型像素偏移量
    for (size_t i = 0; i < tileTiffs.size(); ++i) {
        GDALDatasetH hSrcTile = GDALOpen(tileTiffs[i].c_str(), GA_ReadOnly);
        if (!hSrcTile) continue;

=======
    std::string sMinX = std::to_string(minX), sMinY = std::to_string(minY);
    std::string sMaxX = std::to_string(maxX), sMaxY = std::to_string(maxY);
    std::vector<GDALDatasetH> alignedTiles;
    std::vector<GDALDatasetH> alignedWeights;
    std::vector<GDALDatasetH> sourceDatasets; 
    // 【核心优化 1】：提前记录每一景真实影像的物理边界
    std::vector<TileExtent> extents;
    for (size_t i = 0; i < tileTiffs.size(); ++i) {
        std::string tileVrt = tileTiffs[i] + ".vrt";
        std::string weightVrt = weightTiffs[i] + ".vrt";
        const char* warpOpts[] = {
            "-te", sMinX.c_str(), sMinY.c_str(), sMaxX.c_str(), sMaxY.c_str(),
            "-tr", "0.0001", "0.0001", "-of", "VRT", nullptr
        };
        GDALWarpAppOptions* psOpts = GDALWarpAppOptionsNew(const_cast<char**>(warpOpts), nullptr);
        GDALDatasetH hSrcTile = GDALOpen(tileTiffs[i].c_str(), GA_ReadOnly);
        if (!hSrcTile) { GDALWarpAppOptionsFree(psOpts); continue; }
        // 提取物理坐标边界
        double gt[6];
        if (GDALGetGeoTransform(hSrcTile, gt) == CE_None) {
            TileExtent ext;
            ext.minX = gt[0];
            ext.maxY = gt[3];
            ext.maxX = ext.minX + GDALGetRasterXSize(hSrcTile) * gt[1];
            ext.minY = ext.maxY + GDALGetRasterYSize(hSrcTile) * gt[5]; // gt[5] 是负的像素分辨率
            extents.push_back(ext);
        }
        GDALDatasetH hWarpedTile = GDALWarp(tileVrt.c_str(), nullptr, 1, &hSrcTile, psOpts, nullptr);
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
        GDALDatasetH hSrcWeight = GDALOpen(weightTiffs[i].c_str(), GA_ReadOnly);
        if (!hSrcWeight) {
            GDALClose(hSrcTile);
            extents.pop_back(); // 保持对齐
            continue;
        }
<<<<<<< HEAD

        double gt[6];
        if (GDALGetGeoTransform(hSrcTile, gt) == CE_None) {
            // 计算此图左上角相对于 globalMinX 和 globalMaxY 的精确整数像素偏移
            int offsetX = static_cast<int>(std::round((gt[0] - minX) / resX));
            int offsetY = static_cast<int>(std::round((maxY - gt[3]) / resY));
            
            int w = GDALGetRasterXSize(hSrcTile);
            int h = GDALGetRasterYSize(hSrcTile);

            tileMetas.push_back({hSrcTile, hSrcWeight, offsetX, offsetY, w, h});
=======
        GDALDatasetH hWarpedWeight = GDALWarp(weightVrt.c_str(), nullptr, 1, &hSrcWeight, psOpts, nullptr);
        GDALWarpAppOptionsFree(psOpts);
        if (hWarpedTile != nullptr && hWarpedWeight != nullptr) {
            alignedTiles.push_back(hWarpedTile);
            alignedWeights.push_back(hWarpedWeight);
            sourceDatasets.push_back(hSrcTile);
            sourceDatasets.push_back(hSrcWeight);
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
        } else {
            GDALClose(hSrcTile);
            GDALClose(hSrcWeight);
            extents.pop_back();
        }
    }
<<<<<<< HEAD

    if (tileMetas.empty()) return false;

=======
    if (alignedTiles.empty()) return false;
    // 拉满 GDAL 内部缓存 (例如 4GB) 减少硬盘摩擦
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
    CPLSetConfigOption("GDAL_CACHEMAX", "4096");
    GDALDriverH hDriver = GDALGetDriverByName("GTiff");
    char** pOptions = NULL;
    pOptions = CSLSetNameValue(pOptions, "COMPRESS", "LZW");
    pOptions = CSLSetNameValue(pOptions, "BIGTIFF", "YES");
    pOptions = CSLSetNameValue(pOptions, "TILED", "YES");
    GDALDatasetH hOut = GDALCreate(hDriver, outTiffPath.c_str(), totalWidth, totalHeight, 3, GDT_Byte, pOptions);
    
    double geoTransform[6] = { minX, resX, 0, maxY, 0, -resY };
    GDALSetGeoTransform(hOut, geoTransform);
    GDALSetProjection(hOut, "EPSG:4326");
    for(int i = 1; i <= 3; ++i) {
        GDALRasterBandH bOut = GDALGetRasterBand(hOut, i);
        if(bOut) GDALSetRasterNoDataValue(bOut, 0);
    }
<<<<<<< HEAD

=======
    // 【核心优化 2】：将块大小翻倍至 4096，并提前在堆区申请好物理内存，杜绝循环内的 new/delete
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
    int blockSize = 4096; 
    cv::Mat preAllocSumPixel(blockSize, blockSize, CV_32FC3);
    cv::Mat preAllocSumWeight(blockSize, blockSize, CV_32FC1);
    std::vector<cv::Mat> preAllocBands(3);
    for(int b = 0; b < 3; ++b) preAllocBands[b] = cv::Mat(blockSize, blockSize, CV_8UC1);
    cv::Mat preAllocTileWeight(blockSize, blockSize, CV_32FC1);
<<<<<<< HEAD

    for (int y = 0; y < totalHeight; y += blockSize) {
        int curHeight = std::min(blockSize, totalHeight - y);

        for (int x = 0; x < totalWidth; x += blockSize) {
            int curWidth = std::min(blockSize, totalWidth - x);

            cv::Rect blockRoi(0, 0, curWidth, curHeight);
            cv::Mat sumPixel = preAllocSumPixel(blockRoi);
            cv::Mat sumWeight = preAllocSumWeight(blockRoi);
            sumPixel.setTo(cv::Scalar(0, 0, 0));
            sumWeight.setTo(cv::Scalar(0));

            bool hasIntersection = false;

            for (const auto& tile : tileMetas) {
                // 【核心优化 2】：纯整数包围盒交集计算，避开浮点误差和 VRT 重采样
                int intMinX = std::max(x, tile.pixelOffsetX);
                int intMinY = std::max(y, tile.pixelOffsetY);
                int intMaxX = std::min(x + curWidth, tile.pixelOffsetX + tile.width);
                int intMaxY = std::min(y + curHeight, tile.pixelOffsetY + tile.height);

                // 无交集，直接跳过
                if (intMinX >= intMaxX || intMinY >= intMaxY) continue; 
                hasIntersection = true;

                // 计算真实重叠区域的宽高
                int reqW = intMaxX - intMinX;
                int reqH = intMaxY - intMinY;

                // 目标写入起点的局部坐标（以当前 Block 左上角为原点）
                int dstX = intMinX - x;
                int dstY = intMinY - y;
                cv::Rect activeRoi(dstX, dstY, reqW, reqH);

                // 源图读取起点的局部坐标（以当前 Tile 左上角为原点）
                int srcX = intMinX - tile.pixelOffsetX;
                int srcY = intMinY - tile.pixelOffsetY;

                // 原生读取，绝不多读一个像素的 NoData
                bool validTile = true;
                std::vector<cv::Mat> currentBands(3);
                for(int b = 1; b <= 3; ++b) {
                    currentBands[b-1] = preAllocBands[b-1](activeRoi);
                    currentBands[b-1].setTo(cv::Scalar(0));
                    GDALRasterBandH hBand = GDALGetRasterBand(tile.ds, b);
                    if (hBand) {
                        // 补上最后两个步长参数：1 和 step
                        (void)GDALRasterIO(hBand, GF_Read, srcX, srcY, reqW, reqH, 
                                           currentBands[b-1].data, reqW, reqH, GDT_Byte, 
                                           1, currentBands[b-1].step);
=======
    for (int y = 0; y < totalHeight; y += blockSize) {
        int curHeight = std::min(blockSize, totalHeight - y);
        // 计算当前 Block 的地理 Y 范围
        double blockMaxY = maxY - y * resY;
        double blockMinY = blockMaxY - curHeight * resY;
        for (int x = 0; x < totalWidth; x += blockSize) {
            int curWidth = std::min(blockSize, totalWidth - x);
            // 计算当前 Block 的地理 X 范围
            double blockMinX = minX + x * resX;
            double blockMaxX = blockMinX + curWidth * resX;
            // 使用 OpenCV 的 ROI (感兴趣区域) 机制，不发生真实拷贝，直接映射到预分配的内存上
            cv::Rect roi(0, 0, curWidth, curHeight);
            cv::Mat sumPixel = preAllocSumPixel(roi);
            cv::Mat sumWeight = preAllocSumWeight(roi);
            // 原地清零
            sumPixel.setTo(cv::Scalar(0, 0, 0));
            sumWeight.setTo(cv::Scalar(0));
            bool hasIntersection = false;
            for (size_t i = 0; i < alignedTiles.size(); ++i) {
                // 【核心优化 3】：空间相交检测 (AABB Collision)
                const auto& ext = extents[i];
                double buffer = 0.0002; // 放宽两个像素的容差，防止接缝漏算
                // 如果当前切片的边界和这个 Block 完全不沾边，直接跳过！
                if (blockMinX > ext.maxX + buffer || blockMaxX < ext.minX - buffer ||
                    blockMinY > ext.maxY + buffer || blockMaxY < ext.minY - buffer) {
                    continue; 
                }
                hasIntersection = true;
                bool validTile = true;
                std::vector<cv::Mat> currentBands(3);
                for(int b = 1; b <= 3; ++b) {
                    currentBands[b-1] = preAllocBands[b-1](roi);
                    currentBands[b-1].setTo(cv::Scalar(0));
                    GDALRasterBandH hBand = GDALGetRasterBand(alignedTiles[i], b);
                    if (hBand) {
                        (void)GDALRasterIO(hBand, GF_Read, x, y, curWidth, curHeight, 
                                           currentBands[b-1].data, curWidth, curHeight, GDT_Byte, 0, 0);
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
                    } else { validTile = false; }
                }
                if (!validTile) continue;
                cv::Mat tileData;
                cv::merge(currentBands, tileData);
                tileData.convertTo(tileData, CV_32FC3);
<<<<<<< HEAD

                cv::Mat tileWeight = preAllocTileWeight(activeRoi);
                tileWeight.setTo(cv::Scalar(0));
                GDALRasterBandH hWBand = GDALGetRasterBand(tile.weightDs, 1);
=======
                cv::Mat tileWeight = preAllocTileWeight(roi);
                tileWeight.setTo(cv::Scalar(0));
                GDALRasterBandH hWBand = GDALGetRasterBand(alignedWeights[i], 1);
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
                if (hWBand) {
                    // 补上最后两个步长参数：sizeof(float) 和 step
                    (void)GDALRasterIO(hWBand, GF_Read, srcX, srcY, reqW, reqH, 
                                       tileWeight.data, reqW, reqH, GDT_Float32, 
                                       sizeof(float), tileWeight.step);
                }
                cv::patchNaNs(tileWeight, 0.0);
                cv::max(tileWeight, cv::Scalar(0.0f), tileWeight);
                std::vector<cv::Mat> channels;
                cv::split(tileData, channels);
                for(int c=0; c<3; ++c) channels[c] = channels[c].mul(tileWeight);
                cv::Mat weightedTile;
                cv::merge(channels, weightedTile);
<<<<<<< HEAD

                // 精准累加到 sum 矩阵的有效区域内
                cv::Mat targetSumPixel = preAllocSumPixel(activeRoi);
                cv::Mat targetSumWeight = preAllocSumWeight(activeRoi);
                targetSumPixel += weightedTile;
                targetSumWeight += tileWeight;
            }

            if (!hasIntersection) continue; 

=======
                sumPixel += weightedTile;
                sumWeight += tileWeight;
            }
            // 如果整个 Block 没有任何影像覆盖，直接跳过数学除法和硬盘写入，极大地加速海洋或省外空白区域的处理
            if (!hasIntersection) continue; 
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
            cv::Mat resultFloat;
            std::vector<cv::Mat> sumChannels;
            cv::split(sumPixel, sumChannels);
            cv::Mat weightSafe;
            cv::max(sumWeight, cv::Scalar(1e-5f), weightSafe); 
            for(int c=0; c<3; ++c) {
                cv::divide(sumChannels[c], weightSafe, sumChannels[c]);
                cv::min(sumChannels[c], cv::Scalar(255.0f), sumChannels[c]);
                cv::max(sumChannels[c], cv::Scalar(0.0f), sumChannels[c]);
            }
            cv::merge(sumChannels, resultFloat);
            cv::patchNaNs(resultFloat, 0.0);
            cv::Mat resultByte;
            resultFloat.convertTo(resultByte, CV_8UC3);
            std::vector<cv::Mat> outBands;
            cv::split(resultByte, outBands);
            for(int b = 1; b <= 3; ++b) {
                GDALRasterBandH hOutB = GDALGetRasterBand(hOut, b);
                if (hOutB) {
                    // 补上最后两个步长参数：1 和 step
                    (void)GDALRasterIO(hOutB, GF_Write, x, y, curWidth, curHeight, 
                                       outBands[b-1].data, curWidth, curHeight, GDT_Byte, 
                                       1, outBands[b-1].step);
                }
            }
        }
    }
    GDALClose(hOut);
    for (auto ds : tileMetas) {
        GDALClose(ds.ds);
        GDALClose(ds.weightDs);
    }
    CSLDestroy(pOptions);
    return true;
}
bool MosaicBuilder::Build(const std::vector<GridCell>& grids, 
                          const std::vector<ImageMetadata>& candidates, 
                          const std::string& outTiffPath,
                          const std::string& refBaseMapPath) {
    
    std::map<int, std::vector<const GridCell*>> imageToGrids;
    double globalMinX = 9999.0, globalMaxY = -9999.0, globalMaxX = -9999.0, globalMinY = 9999.0;

    for (const auto& g : grids) {
        if (g.isTarget && g.isCovered && g.bestImageIdx >= 0) {
            imageToGrids[g.bestImageIdx].push_back(&g);
            globalMinX = std::min(globalMinX, g.minX);
            globalMaxY = std::max(globalMaxY, g.maxY);
            globalMaxX = std::max(globalMaxX, g.maxX);
            globalMinY = std::min(globalMinY, g.minY);
        }
    }

    if (imageToGrids.empty()) return false;
    SuperDebug::Info("开始生成镶嵌切片，参与影像总数: {}...", imageToGrids.size());

    // 稍微向外扩充一点保证边缘不丢像素
    globalMinX -= 0.005; globalMaxY += 0.005; 
    globalMaxX += 0.005; globalMinY -= 0.005;

    std::vector<std::string> tempMaskedTiffs;
    std::vector<std::string> tempWeightTiffs;

    for (const auto& pair : imageToGrids) {
        int imgIdx = pair.first;
        const auto& gridList = pair.second;
        
        std::string tciPath = FindTciImage(candidates[imgIdx].filePath);
        if(tciPath.empty()) continue;

        // 步骤 1: 构造精确的多边形掩膜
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

        // 步骤 2: GDALWarp 物理抠图（此处统一投影和分辨率）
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

        // 步骤 3: 匀色算法
        SuperDebug::Info(">> 正在对纯净切片 {} 进行匀色...", imgIdx);
        std::string finalBalancedPath = fs::path(outTiffPath).parent_path().string() + "/tmp_final_" + std::to_string(imgIdx) + ".tif";
        
        bool isBalanced = RSPIP::Algorithm::ColorBalance::TileColorBalancer::ProcessTile(tempMaskedPath, refBaseMapPath, finalBalancedPath);
        std::string pathForWeightMap = isBalanced ? finalBalancedPath : tempMaskedPath;
        std::string weightPath = fs::path(outTiffPath).parent_path().string() + "/tmp_weight_" + std::to_string(imgIdx) + ".tif";

        // 步骤 4: 生成权重图
        if (GenerateWeightMap(pathForWeightMap, weightPath)) {
            tempMaskedTiffs.push_back(pathForWeightMap);
            tempWeightTiffs.push_back(weightPath);
        }

        VSIUnlink(memVectorPath.c_str()); 
        if (isBalanced) {
            std::error_code ec;
            fs::remove(tempMaskedPath, ec);
        }
    }

    // 步骤 F: 羽化融合
    SuperDebug::Info("生成最终大图 (羽化融合)...");
    std::string finalOutPath = GetSafeOutputPath(outTiffPath);
    bool isSuccess = DistanceWeightedBlend(tempMaskedTiffs, tempWeightTiffs, finalOutPath, 
                                           globalMinX, globalMinY, globalMaxX, globalMaxY);

    for (const auto& t : tempMaskedTiffs) { fs::remove(t); fs::remove(t + ".vrt"); }
    for (const auto& w : tempWeightTiffs) { fs::remove(w); fs::remove(w + ".vrt"); }

    if (isSuccess) SuperDebug::Info("镶嵌大图保存成功: {}", finalOutPath);
    return isSuccess;
}
<<<<<<< HEAD

} 
=======
} 
>>>>>>> a8c4a1d7d8892cc4e2cc84c48fd0da40019fc357
