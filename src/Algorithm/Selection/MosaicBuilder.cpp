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

bool MosaicBuilder::GenerateWeightMap(const std::string& inputTiff, const std::string& outputWeightTiff) {
    GDALDatasetH hSrc = GDALOpen(inputTiff.c_str(), GA_ReadOnly);
    if (!hSrc) return false;

    int width = GDALGetRasterXSize(hSrc);
    int height = GDALGetRasterYSize(hSrc);

    cv::Mat mask(height, width, CV_8UC1, cv::Scalar(0));
    
    // 【修复 1】：读取全部 3 个波段生成掩膜。只要任何一个波段 > 0，即视为有效像素
    // 彻底杜绝暗色地物被误认为 NoData 孔洞的现象
    for (int b = 1; b <= 3; ++b) {
        GDALRasterBandH hBand = GDALGetRasterBand(hSrc, b);
        if (hBand) {
            cv::Mat bandMat(height, width, CV_8UC1, cv::Scalar(0));
            (void)GDALRasterIO(hBand, GF_Read, 0, 0, width, height, bandMat.data, width, height, GDT_Byte, 0, 0);
            cv::bitwise_or(mask, bandMat, mask); // 并集累加
        }
    }

    // 转换为标准二值掩膜 (有效区=255)
    cv::threshold(mask, mask, 0, 255, cv::THRESH_BINARY);

    // 强行锁死边缘，保证距离变换起点的连续性
    cv::rectangle(mask, cv::Point(0, 0), cv::Point(width - 1, height - 1), cv::Scalar(0), 1);

    cv::Mat weight;
    // 【修复 2】：使用精确距离变换，且**绝对禁止归一化**。
    // 让绝对距离(例如 100像素)直接参与运算，保证不同大小切片的羽化梯度绝对公平
    cv::distanceTransform(mask, weight, cv::DIST_L2, cv::DIST_MASK_PRECISE);

    GDALDriverH hDriver = GDALGetDriverByName("GTiff");
    char** papszOptions = NULL;
    papszOptions = CSLSetNameValue(papszOptions, "COMPRESS", "LZW");
    GDALDatasetH hDst = GDALCreate(hDriver, outputWeightTiff.c_str(), width, height, 1, GDT_Float32, papszOptions);
    
    double adfGeoTransform[6];
    if (GDALGetGeoTransform(hSrc, adfGeoTransform) == CE_None) {
        GDALSetGeoTransform(hDst, adfGeoTransform);
    }
    const char* pszProj = GDALGetProjectionRef(hSrc);
    if (pszProj != nullptr && strlen(pszProj) > 0) {
        GDALSetProjection(hDst, pszProj);
    }

    GDALRasterBandH hDstBand = GDALGetRasterBand(hDst, 1);
    if (hDstBand) {
        GDALSetRasterNoDataValue(hDstBand, 0); 
        (void)GDALRasterIO(hDstBand, GF_Write, 0, 0, width, height, weight.data, width, height, GDT_Float32, 0, 0);
    }
    
    GDALClose(hDst);
    GDALClose(hSrc);
    CSLDestroy(papszOptions);
    return true;
}

bool MosaicBuilder::DistanceWeightedBlend(const std::vector<std::string>& tileTiffs,
                                          const std::vector<std::string>& weightTiffs,
                                          const std::string& outTiffPath,
                                          double minX, double minY, double maxX, double maxY) {
    double resX = 0.0001, resY = 0.0001;
    int totalWidth = static_cast<int>(std::round((maxX - minX) / resX));
    int totalHeight = static_cast<int>(std::round((maxY - minY) / resY));

    std::string sMinX = std::to_string(minX), sMinY = std::to_string(minY);
    std::string sMaxX = std::to_string(maxX), sMaxY = std::to_string(maxY);

    std::vector<GDALDatasetH> alignedTiles;
    std::vector<GDALDatasetH> alignedWeights;
    std::vector<GDALDatasetH> sourceDatasets; 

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
        GDALDatasetH hWarpedTile = GDALWarp(tileVrt.c_str(), nullptr, 1, &hSrcTile, psOpts, nullptr);

        GDALDatasetH hSrcWeight = GDALOpen(weightTiffs[i].c_str(), GA_ReadOnly);
        if (!hSrcWeight) {
            GDALWarpAppOptionsFree(psOpts);
            if (hWarpedTile) GDALClose(hWarpedTile);
            GDALClose(hSrcTile);
            continue;
        }
        GDALDatasetH hWarpedWeight = GDALWarp(weightVrt.c_str(), nullptr, 1, &hSrcWeight, psOpts, nullptr);
        
        GDALWarpAppOptionsFree(psOpts);

        if (hWarpedTile != nullptr && hWarpedWeight != nullptr) {
            alignedTiles.push_back(hWarpedTile);
            alignedWeights.push_back(hWarpedWeight);
            sourceDatasets.push_back(hSrcTile);
            sourceDatasets.push_back(hSrcWeight);
        } else {
            if (hWarpedTile) GDALClose(hWarpedTile);
            if (hWarpedWeight) GDALClose(hWarpedWeight);
            GDALClose(hSrcTile);
            GDALClose(hSrcWeight);
        }
    }

    if (alignedTiles.empty()) return false;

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

    int blockSize = 2048;
    for (int y = 0; y < totalHeight; y += blockSize) {
        int curHeight = std::min(blockSize, totalHeight - y);
        for (int x = 0; x < totalWidth; x += blockSize) {
            int curWidth = std::min(blockSize, totalWidth - x);
            
            cv::Mat sumPixel(curHeight, curWidth, CV_32FC3, cv::Scalar(0,0,0));
            cv::Mat sumWeight(curHeight, curWidth, CV_32FC1, cv::Scalar(0));
            
            for (size_t i = 0; i < alignedTiles.size(); ++i) {
                std::vector<cv::Mat> bands(3);
                bool validTile = true;
                for(int b = 1; b <= 3; ++b) {
                    bands[b-1] = cv::Mat(curHeight, curWidth, CV_8UC1, cv::Scalar(0));
                    GDALRasterBandH hBand = GDALGetRasterBand(alignedTiles[i], b);
                    if (hBand) {
                        (void)GDALRasterIO(hBand, GF_Read, x, y, curWidth, curHeight, 
                                           bands[b-1].data, curWidth, curHeight, GDT_Byte, 0, 0);
                    } else {
                        validTile = false;
                    }
                }
                if (!validTile) continue;

                cv::Mat tileData;
                cv::merge(bands, tileData);
                tileData.convertTo(tileData, CV_32FC3);

                cv::Mat tileWeight(curHeight, curWidth, CV_32FC1, cv::Scalar(0));
                GDALRasterBandH hWBand = GDALGetRasterBand(alignedWeights[i], 1);
                if (hWBand) {
                    (void)GDALRasterIO(hWBand, GF_Read, x, y, curWidth, curHeight, 
                                       tileWeight.data, curWidth, curHeight, GDT_Float32, 0, 0);
                }

                cv::patchNaNs(tileWeight, 0.0);
                // 移除了之前的上限截断 (1.0)，允许绝对距离发挥作用
                cv::max(tileWeight, cv::Scalar(0.0f), tileWeight);

                std::vector<cv::Mat> channels;
                cv::split(tileData, channels);
                for(int c=0; c<3; ++c) channels[c] = channels[c].mul(tileWeight);
                cv::Mat weightedTile;
                cv::merge(channels, weightedTile);

                sumPixel += weightedTile;
                sumWeight += tileWeight;
            }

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

            // 【修复 3】：写入最终影像前，进行最后的 NaN 清洗
            // 彻底防止任何未定义的浮点异常被转换为 uchar 的 255 (白点)
            cv::patchNaNs(resultFloat, 0.0);

            cv::Mat resultByte;
            resultFloat.convertTo(resultByte, CV_8UC3);
            std::vector<cv::Mat> outBands;
            cv::split(resultByte, outBands);
            for(int b = 1; b <= 3; ++b) {
                GDALRasterBandH hOutB = GDALGetRasterBand(hOut, b);
                if (hOutB) {
                    (void)GDALRasterIO(hOutB, GF_Write, x, y, curWidth, curHeight, 
                                       outBands[b-1].data, curWidth, curHeight, GDT_Byte, 0, 0);
                }
            }
        }
    }

    GDALClose(hOut);
    for (auto ds : alignedTiles) GDALClose(ds);
    for (auto ds : alignedWeights) GDALClose(ds);
    for (auto ds : sourceDatasets) GDALClose(ds);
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

        // 步骤 2: GDALWarp 物理抠图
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

} // 确保这里只有一个大括号，正确闭合命名空间