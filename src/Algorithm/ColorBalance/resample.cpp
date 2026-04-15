#include <gdal_priv.h>
#include <gdal_utils.h>
#include <vector>
#include <string>

// 从全省底图提取参考瓦片并对齐尺寸
bool ExtractAndMatchReference(const std::string& bigRefPath, const std::string& tilePath, const std::string& outRefTilePath) {
    GDALDatasetH hTileDS = GDALOpen(tilePath.c_str(), GA_ReadOnly);
    GDALDatasetH hBigRefDS = GDALOpen(bigRefPath.c_str(), GA_ReadOnly);

    if (!hTileDS || !hBigRefDS) {
        if(hTileDS) GDALClose(hTileDS);
        if(hBigRefDS) GDALClose(hBigRefDS);
        return false;
    }

    int xSize = GDALGetRasterXSize(hTileDS);
    int ySize = GDALGetRasterYSize(hTileDS);
    int bandCount = GDALGetRasterCount(hTileDS); // 获取原图的波段数
    
    double adfGeoTransform[6];
    GDALGetGeoTransform(hTileDS, adfGeoTransform);

    double minX = adfGeoTransform[0];
    double maxY = adfGeoTransform[3];
    double maxX = minX + adfGeoTransform[1] * xSize;
    double minY = maxY + adfGeoTransform[5] * ySize; 

    std::vector<std::string> warpOptsStr = {
        "-te", std::to_string(minX), std::to_string(minY), std::to_string(maxX), std::to_string(maxY),
        "-ts", std::to_string(xSize), std::to_string(ySize),
        "-r", "bilinear",
        "-of", "GTiff"
    };

    if (bandCount == 4) {
        warpOptsStr.push_back("-dstalpha");
    }

    std::vector<const char*> warpOpts;
    for (const auto& s : warpOptsStr) warpOpts.push_back(s.c_str());
    warpOpts.push_back(nullptr);

    GDALWarpAppOptions* psWarpOpts = GDALWarpAppOptionsNew((char**)warpOpts.data(), nullptr);
    GDALDatasetH hOutDS = GDALWarp(outRefTilePath.c_str(), nullptr, 1, &hBigRefDS, psWarpOpts, nullptr);

    GDALWarpAppOptionsFree(psWarpOpts);
    GDALClose(hTileDS);
    GDALClose(hBigRefDS);

    if (hOutDS) {
        GDALClose(hOutDS);
        return true;
    }
    return false;
}