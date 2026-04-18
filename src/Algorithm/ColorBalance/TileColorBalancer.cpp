#include "Algorithm/ColorBalance/TileColorBalancer.h"
#include "Algorithm/ColorBalance/starfm.h"
#include <filesystem>
#include <iostream>
#include <opencv2/opencv.hpp>
#include <gdal_priv.h>

extern bool ExtractAndMatchReference(const std::string& bigRefPath, const std::string& tilePath, const std::string& outRefTilePath);

namespace fs = std::filesystem;
namespace RSPIP::Algorithm::ColorBalance {

// 【步骤2的核心】：使用空间滤波提取纯净低频色彩，不改变物理矩阵大小
static bool GenerateVirtualLowPass(const std::string& inputPath, const std::string& outputPath) {
    GDALDataset* poSrcDS = (GDALDataset*)GDALOpen(inputPath.c_str(), GA_ReadOnly);
    if (!poSrcDS) return false;

    int w = poSrcDS->GetRasterXSize();
    int h = poSrcDS->GetRasterYSize();
    int bands = poSrcDS->GetRasterCount();
    GDALDataType type = poSrcDS->GetRasterBand(1)->GetRasterDataType();

    // 创建输出文件：注意这里的 w 和 h 直接继承了原图，保证了绝对 1:1 对齐
    GDALDriver* poDriver = GetGDALDriverManager()->GetDriverByName("GTiff");
    GDALDataset* poDstDS = poDriver->Create(outputPath.c_str(), w, h, bands, type, nullptr);
    
    double gt[6];
    if (poSrcDS->GetGeoTransform(gt) == CE_None) poDstDS->SetGeoTransform(gt);
    poDstDS->SetProjection(poSrcDS->GetProjectionRef());

    for (int b = 1; b <= bands; ++b) {
        cv::Mat mat(h, w, CV_8UC1);
        poSrcDS->GetRasterBand(b)->RasterIO(GF_Read, 0, 0, w, h, mat.data, w, h, GDT_Byte, 0, 0);
        
        if (b <= 3) {
            // 提取基底色彩：使用高斯滤波替换均值滤波，消除振铃效应且严格破坏边缘
            cv::GaussianBlur(mat, mat, cv::Size(15, 15), 0);
        }
        
        poDstDS->GetRasterBand(b)->RasterIO(GF_Write, 0, 0, w, h, mat.data, w, h, GDT_Byte, 0, 0);
    }

    GDALClose(poSrcDS);
    GDALClose(poDstDS);
    return true;
}

bool TileColorBalancer::ProcessTile(const std::string& inputTileH1, 
                                    const std::string& bigRefBaseMap, 
                                    const std::string& outputBalanced) {
    fs::path outPath(outputBalanced);
    std::string baseDir = outPath.parent_path().string();
    std::string stem = outPath.stem().string();

    std::string refTileUpL2 = baseDir + "/" + stem + "_refup.tif";
    std::string virtualLowL1 = baseDir + "/" + stem + "_vlow.tif";

    // 第一步：从大底图中抠出对应范围的 L2
    if (!ExtractAndMatchReference(bigRefBaseMap, inputTileH1, refTileUpL2)) {
        std::cerr << "错误：提取参考瓦片失败！" << std::endl;
        return false;
    }

    // 第二步：使用 OpenCV 低通滤波生成虚拟低分影像 L1 (完美 1:1 对齐)
    if (!GenerateVirtualLowPass(inputTileH1, virtualLowL1)) {
        std::cerr << "错误：生成虚拟低分影像失败！" << std::endl;
        return false;
    }

    // 第三步：交给现有的 STARFM 框架
    STARFM_Optimized<GByte> starfm;
    bool success = starfm.ProcessFullImage(inputTileH1, virtualLowL1, refTileUpL2, outputBalanced);

    if (success) {
        std::error_code ec;
        fs::remove(refTileUpL2, ec);
        fs::remove(virtualLowL1, ec);
    }

    return success;
}

}