#include <gdal_priv.h>
#include <iostream>
#include <cmath>
#include <omp.h> // 引入 OpenMP
#include "Algorithm/ColorBalance/tools.h"

using namespace std;

int colorbalance_image2image_RGB(string RootPath1, string RootPath2, string RootPath3) {
    // 根据论文逻辑：
    // RootPath1: 参考底图 (提供结构和目标尺度)
    // RootPath2: 源高分影像 (提供要保留的原始色彩)
    string refStrPath = RootPath1; 
    string srcColorPath = RootPath2; 
    string outPath = RootPath3;

    GDALDataset* dsRefStruct = (GDALDataset*)GDALOpen(refStrPath.c_str(), GA_ReadOnly);
    GDALDataset* dsSrcColor = (GDALDataset*)GDALOpen(srcColorPath.c_str(), GA_ReadOnly);

    if (!dsRefStruct || !dsSrcColor) return -1;

    int width = dsRefStruct->GetRasterXSize();
    int height = dsRefStruct->GetRasterYSize();
    int bands = dsRefStruct->GetRasterCount();
    GDALDataType deepth = dsRefStruct->GetRasterBand(1)->GetRasterDataType();

    int batchsize = 1024;
    int nxNum = (width - 1) / batchsize + 1; 
    int nyNum = (height - 1) / batchsize + 1; 

    GByte* pScanRef = new GByte[batchsize * batchsize * bands];
    GByte* pScanSrc = new GByte[batchsize * batchsize * bands];

    int valid_pixels = 0;
    double B_mean_ref = 0, G_mean_ref = 0, R_mean_ref = 0;
    double B_mean_src = 0, G_mean_src = 0, R_mean_src = 0;

    // =====================================================================
    // 第一遍：严格在【绝对交集】区域内求均值，彻底消灭空间统计错位
    // =====================================================================
    for (int nYI = 0; nYI < nyNum; nYI++) {
        for (int nXI = 0; nXI < nxNum; nXI++) {
            int pafsizex = (nXI == nxNum - 1) ? (width - 1) % batchsize + 1 : batchsize;
            int pafsizey = (nYI == nyNum - 1) ? (height - 1) % batchsize + 1 : batchsize;

            dsRefStruct->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, pScanRef, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands, pafsizex * bands, 1);
            dsSrcColor->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, pScanSrc, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands, pafsizex * bands, 1);

            // 限制 40 线程，并使用 reduction 防止多线程累加时产生数据竞争
            #pragma omp parallel for num_threads(40) reduction(+:valid_pixels, B_mean_ref, G_mean_ref, R_mean_ref, B_mean_src, G_mean_src, R_mean_src)
            for (int i = 0; i < pafsizex * pafsizey; i++) {
                int offset = i * bands;
                // 必须保证两张图在当前像元都是非 0 真实数据，才计入统计池
                if ((pScanRef[offset] != 0 || pScanRef[offset+1] != 0 || pScanRef[offset+2] != 0) &&
                    (pScanSrc[offset] != 0 || pScanSrc[offset+1] != 0 || pScanSrc[offset+2] != 0)) {
                    
                    valid_pixels++;
                    B_mean_ref += pScanRef[offset + 2];
                    G_mean_ref += pScanRef[offset + 1];
                    R_mean_ref += pScanRef[offset];

                    B_mean_src += pScanSrc[offset + 2];
                    G_mean_src += pScanSrc[offset + 1];
                    R_mean_src += pScanSrc[offset];
                }
            }
        }
    }

    if (valid_pixels > 0) {
        B_mean_ref /= valid_pixels; G_mean_ref /= valid_pixels; R_mean_ref /= valid_pixels;
        B_mean_src /= valid_pixels; G_mean_src /= valid_pixels; R_mean_src /= valid_pixels;
    }

    // =====================================================================
    // 第二遍：利用绝对交集的均值，求解方差
    // =====================================================================
    double B_std_ref = 0, G_std_ref = 0, R_std_ref = 0;
    double B_std_src = 0, G_std_src = 0, R_std_src = 0;

    for (int nYI = 0; nYI < nyNum; nYI++) {
        for (int nXI = 0; nXI < nxNum; nXI++) {
            int pafsizex = (nXI == nxNum - 1) ? (width - 1) % batchsize + 1 : batchsize;
            int pafsizey = (nYI == nyNum - 1) ? (height - 1) % batchsize + 1 : batchsize;

            dsRefStruct->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, pScanRef, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands, pafsizex * bands, 1);
            dsSrcColor->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, pScanSrc, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands, pafsizex * bands, 1);

            // 同样限制 40 线程，加入方差累加的 reduction
            #pragma omp parallel for num_threads(40) reduction(+:B_std_ref, G_std_ref, R_std_ref, B_std_src, G_std_src, R_std_src)
            for (int i = 0; i < pafsizex * pafsizey; i++) {
                int offset = i * bands;
                if ((pScanRef[offset] != 0 || pScanRef[offset+1] != 0 || pScanRef[offset+2] != 0) &&
                    (pScanSrc[offset] != 0 || pScanSrc[offset+1] != 0 || pScanSrc[offset+2] != 0)) {
                    
                    B_std_ref += pow(pScanRef[offset + 2] - B_mean_ref, 2);
                    G_std_ref += pow(pScanRef[offset + 1] - G_mean_ref, 2);
                    R_std_ref += pow(pScanRef[offset] - R_mean_ref, 2);

                    B_std_src += pow(pScanSrc[offset + 2] - B_mean_src, 2);
                    G_std_src += pow(pScanSrc[offset + 1] - G_mean_src, 2);
                    R_std_src += pow(pScanSrc[offset] - R_mean_src, 2);
                }
            }
        }
    }

    if (valid_pixels > 0) {
        B_std_ref = sqrt(B_std_ref / valid_pixels); G_std_ref = sqrt(G_std_ref / valid_pixels); R_std_ref = sqrt(R_std_ref / valid_pixels);
        B_std_src = sqrt(B_std_src / valid_pixels); G_std_src = sqrt(G_std_src / valid_pixels); R_std_src = sqrt(R_std_src / valid_pixels);
    }

    // =====================================================================
    // 第三遍：计算统一增益，重构并写入结果
    // =====================================================================
    GDALDriver* pDriver = GetGDALDriverManager()->GetDriverByName("GTIFF");
    GDALDataset* dataset_out = pDriver->Create(outPath.c_str(), width, height, bands, deepth, NULL);
    if (dataset_out) {
        double adfGeoTransform[6];
        if (dsRefStruct->GetGeoTransform(adfGeoTransform) == CE_None) dataset_out->SetGeoTransform(adfGeoTransform);
        dataset_out->SetProjection(dsRefStruct->GetProjectionRef());
    }

    // 计算统一且受限的增益，防止高光爆炸和色彩扭曲
    double gain_b = (B_std_ref < 1e-5) ? 1.0 : (B_std_src / B_std_ref);
    double gain_g = (G_std_ref < 1e-5) ? 1.0 : (G_std_src / G_std_ref);
    double gain_r = (R_std_ref < 1e-5) ? 1.0 : (R_std_src / R_std_ref);
    double unified_gain = (gain_b + gain_g + gain_r) / 3.0;

    if (unified_gain > 2.5) unified_gain = 2.5;
    if (unified_gain < 0.4) unified_gain = 0.4;

    for (int nYI = 0; nYI < nyNum; nYI++) {
        for (int nXI = 0; nXI < nxNum; nXI++) {
            int pafsizex = (nXI == nxNum - 1) ? (width - 1) % batchsize + 1 : batchsize;
            int pafsizey = (nYI == nyNum - 1) ? (height - 1) % batchsize + 1 : batchsize;

            dsRefStruct->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, pScanRef, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands, pafsizex * bands, 1);

            // 第三遍是独立写入，没有数据竞争问题，直接开 40 线程并发算
            #pragma omp parallel for num_threads(40)
            for (int i = 0; i < pafsizex * pafsizey; i++) {
                int offset = i * bands;
                if (pScanRef[offset] != 0 || pScanRef[offset+1] != 0 || pScanRef[offset+2] != 0) {
                    
                    float b_val = (float)((pScanRef[offset + 2] - B_mean_ref) * unified_gain + B_mean_src);
                    float g_val = (float)((pScanRef[offset + 1] - G_mean_ref) * unified_gain + G_mean_src);
                    float r_val = (float)((pScanRef[offset] - R_mean_ref) * unified_gain + R_mean_src);

                    Threshold_processing(&b_val);
                    Threshold_processing(&g_val);
                    Threshold_processing(&r_val);

                    pScanRef[offset + 2] = (GByte)b_val;
                    pScanRef[offset + 1] = (GByte)g_val;
                    pScanRef[offset] = (GByte)r_val;
                }
            }
            dataset_out->RasterIO(GF_Write, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, pScanRef, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands, pafsizex * bands, 1);
        }
    }

    GDALClose((GDALDatasetH)dsRefStruct);
    GDALClose((GDALDatasetH)dsSrcColor);
    GDALClose((GDALDatasetH)dataset_out);
    delete[] pScanRef;
    delete[] pScanSrc;

    return 0;
}