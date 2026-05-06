#include "Algorithm/Selection/MetadataExtractor.h"
#include "Util/SuperDebug.hpp"
#include <gdal_priv.h>
#include <ogr_geometry.h>
#include <ogr_spatialref.h>
#include <filesystem>
#include <cmath>
#include <map>
#include <algorithm> 
namespace fs = std::filesystem;
namespace RSPIP {
namespace Algorithm {
namespace Selection {

// 通用辅助函数：在 SAFE 目录下寻找指定后缀的影像文件
static std::string FindImageBySuffix(const std::string& safePath, const std::string& suffix) {
    try {
        auto options = fs::directory_options::skip_permission_denied;
        for (const auto& entry : fs::recursive_directory_iterator(safePath, options)) {
            if (entry.is_regular_file()) {
                std::string path = entry.path().string();
                std::string pathLower = path;
                std::string suffixLower = suffix;
                std::transform(pathLower.begin(), pathLower.end(), pathLower.begin(), ::tolower);
                std::transform(suffixLower.begin(), suffixLower.end(), suffixLower.begin(), ::tolower);

                if (pathLower.find(suffixLower) != std::string::npos) {
                    return path;
                }
            }
        }
    } catch (const std::exception& e) {
        SuperDebug::Error("遍历目录发生严重异常: {}", e.what());
    }
    return "";
}
//转换坐标系并提取边界
::OGRGeometry* MetadataExtractor::ExtractFootprint(GDALDataset* ds) {
    if (!ds) return nullptr;
    double gt[6];
    if (ds->GetGeoTransform(gt) != CE_None) return nullptr;

    int w = ds->GetRasterXSize();
    int h = ds->GetRasterYSize();

    OGRLinearRing ring;
    ring.addPoint(gt[0], gt[3]);
    ring.addPoint(gt[0] + w * gt[1], gt[3]);
    ring.addPoint(gt[0] + w * gt[1], gt[3] + h * gt[5]);
    ring.addPoint(gt[0], gt[3] + h * gt[5]);
    ring.addPoint(gt[0], gt[3]);

    OGRPolygon* poly = (OGRPolygon*)OGRGeometryFactory::createGeometry(wkbPolygon);
    poly->addRing(&ring);

    const char* projWKT = ds->GetProjectionRef();
    if (projWKT && strlen(projWKT) > 0) {
        OGRSpatialReference sourceSRS, targetSRS;
        sourceSRS.importFromWkt(projWKT);
        targetSRS.importFromEPSG(4326);
        sourceSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        targetSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

        OGRCoordinateTransformation* transform = OGRCreateCoordinateTransformation(&sourceSRS, &targetSRS);
        if (transform) {
            poly->transform(transform);
            OGRCoordinateTransformation::DestroyCT(transform);
        }
    }
    return poly;
}

ImageMetadata MetadataExtractor::Extract(const std::string& filePath) {
    ImageMetadata meta;
    meta.filePath = filePath;
    meta.fileName = fs::path(filePath).filename().string();

    // 1. 提取成像时间
    size_t timePos = meta.fileName.find("_20");
    if (timePos != std::string::npos && timePos + 9 <= meta.fileName.length()) {
        meta.dateStr = meta.fileName.substr(timePos + 1, 8);
    } else {
        meta.dateStr = "19700101"; 
    }

    // 2. 获取 SCL 与 TCI 路径
    std::string sclPath = FindImageBySuffix(filePath, "_scl_20m.jp2");
    std::string tciPath = FindImageBySuffix(filePath, "_tci_10m.jp2");

    if (sclPath.empty() || tciPath.empty()) {
        SuperDebug::Error("【文件寻找失败】SCL或TCI缺失 -> {}", meta.fileName);
        return meta;
    }

    GDALDataset* sclDs = (GDALDataset*)GDALOpen(sclPath.c_str(), GA_ReadOnly);
    GDALDataset* tciDs = (GDALDataset*)GDALOpen(tciPath.c_str(), GA_ReadOnly);

    if (!sclDs || !tciDs) {
        SuperDebug::Error("【GDAL解码失败】尝试打开 SCL或TCI 失败");
        if (sclDs) GDALClose(sclDs);
        if (tciDs) GDALClose(tciDs);
        return meta;
    }

    // 3. 提取空间参考和边界
    meta.nativeProjWKT = tciDs->GetProjectionRef();
    meta.footprint = ExtractFootprint(tciDs);
    
    if (!meta.footprint) {
        SuperDebug::Error("【边界提取失败】无法读取 GeoTransform: {}", meta.fileName);
        GDALClose(sclDs);
        GDALClose(tciDs);
        return meta;
    }

    // 4. 准备影像数据缓冲
    int tciW = tciDs->GetRasterXSize();
    int tciH = tciDs->GetRasterYSize();
    int sclW = sclDs->GetRasterXSize();
    int sclH = sclDs->GetRasterYSize();

    double gt[6];
    tciDs->GetGeoTransform(gt);

    meta.mask.width = tciW;
    meta.mask.height = tciH;
    meta.mask.minX = gt[0];
    meta.mask.maxY = gt[3];
    meta.mask.pixelWidth = gt[1];
    meta.mask.pixelHeight = gt[5]; 
    meta.mask.data.resize(tciW * tciH, 0); // 初始全设为0(无效区)

    std::vector<uint8_t> sclBuffer(sclW * sclH);
    std::vector<uint8_t> tciBuffer(tciW * tciH);
    
    CPLErr errScl = sclDs->GetRasterBand(1)->RasterIO(GF_Read, 0, 0, sclW, sclH, sclBuffer.data(), sclW, sclH, GDT_Byte, 0, 0);
    CPLErr errTci = tciDs->GetRasterBand(1)->RasterIO(GF_Read, 0, 0, tciW, tciH, tciBuffer.data(), tciW, tciH, GDT_Byte, 0, 0);

    if (errScl != CE_None || errTci != CE_None) {
        SuperDebug::Error("底层像元读取失败，已跳过: {}", meta.fileName);
        GDALClose(sclDs);
        GDALClose(tciDs);
        return meta; 
    }

    // 5. 核心质量评估参数初始化
    long long clearPixels = 0;             // 优质晴空像元数 (状态2)
    long long totalValidPixels = 0;        // 物理上有数据的总像元数 (状态1+2，用于算宏观云量)
    long long totalPixels = tciW * tciH;   // 理论总像元数
    std::vector<long long> histogram(256, 0); 
    double totalGradient = 0.0;            

    // 6. 逐像素遍历计算
    for (int y = 0; y < tciH; ++y) {
        for (int x = 0; x < tciW; ++x) {
            int sclX = std::min(x / 2, sclW - 1);
            int sclY = std::min(y / 2, sclH - 1);
            uint8_t sclVal = sclBuffer[sclY * sclW + sclX];
            uint8_t pixelVal = tciBuffer[y * tciW + x];
            if (sclVal == 0 || pixelVal == 0) {
                continue; 
            }
            totalValidPixels++; 
            // 判断是否为晴空
            if (sclVal != 3 && sclVal != 8 && sclVal != 9 && sclVal != 10 && pixelVal < 254) {
                meta.mask.data[y * tciW + x] = 2; // 标记为晴空
                clearPixels++;

                // 统计灰度直方图，用于后续计算信息熵
                histogram[pixelVal]++; 

                // 计算一阶差分梯度
                if (x < tciW - 1 && y < tciH - 1) {
                    double dx = static_cast<double>(tciBuffer[y * tciW + x + 1]) - pixelVal;
                    double dy = static_cast<double>(tciBuffer[(y + 1) * tciW + x]) - pixelVal;
                    totalGradient += std::sqrt((dx * dx + dy * dy) / 2.0);
                }
            } else {
                meta.mask.data[y * tciW + x] = 1; // 标记为云遮挡
            }
        }
    }
    meta.score = totalPixels > 0 ? (double)clearPixels / totalPixels : 0.0;
    meta.cloudPercent = totalValidPixels > 0 ? (1.0 - (double)clearPixels / totalValidPixels) * 100.0 : 100.0;
    if (clearPixels > 0) {
        meta.averageGradient = totalGradient / clearPixels; // 只在晴空区求梯度均值
        double entropy = 0.0;
        for (int i = 0; i < 256; ++i) {
            if (histogram[i] > 0) {
                double p = (double)histogram[i] / clearPixels; // 计算该灰度的概率密度
                entropy -= p * std::log2(p);
            }
        }
        meta.entropy = entropy;
    }
    SuperDebug::Info("影像评估完毕: {}, 晴空率:{:.2f}%, 梯度:{:.2f}, 信息熵:{:.2f}", 
                     meta.fileName, meta.score * 100.0, meta.averageGradient, meta.entropy);

    GDALClose(sclDs);
    GDALClose(tciDs);
    return meta;
}

}
}
}