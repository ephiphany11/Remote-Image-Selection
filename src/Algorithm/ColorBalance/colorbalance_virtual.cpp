#include <gdal_priv.h>
#include <iostream>
#include <cmath>
#include "Algorithm/ColorBalance/tools.h" // 工具库

using namespace std;

int colorbalance_image2image_RGB(string RootPath1, string RootPath2, string RootPath3) {
    string Imagepath = RootPath1; // 结构图 (L_t2)
    string refpath = RootPath2;   // 色彩图 (H_t1)
    string Path_out = RootPath3;

    double B_mean_target = 0, B_std_target = 0, G_mean_target = 0, G_std_target = 0, R_mean_target = 0, R_std_target = 0;
    double H_mean_target = 0, H_std_target = 0, S_mean_target = 0, S_std_target = 0, V_mean_target = 0, V_std_target = 0;

    // 提取高分原图的目标色彩统计量
    GetRefPara_HSV_single(refpath, &B_mean_target, &G_mean_target, &R_mean_target, &H_mean_target, &S_mean_target, &V_mean_target, 
                          &B_std_target, &G_std_target, &R_std_target, &H_std_target, &S_std_target, &V_std_target);

    GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
    if (!imageDataset) return -1;

    int width = imageDataset->GetRasterXSize();
    int height = imageDataset->GetRasterYSize();
    int bands = imageDataset->GetRasterCount();
    GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
    
    int batchsize = 1024;
    int nxNum = (width - 1) / batchsize + 1; 
    int nyNum = (height - 1) / batchsize + 1; 
    int pafsizex, pafsizey;                  
    
    GByte* ppafScan = new GByte[batchsize * batchsize * bands];

    int pixel_num = 0;
    double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0;

    // 第一遍：求结构图均值
    for (int nYI = 0; nYI < nyNum; nYI++) {
        for (int nXI = 0; nXI < nxNum; nXI++) {
            pafsizex = (nXI == nxNum - 1) ? (width - 1) % batchsize + 1 : batchsize;
            pafsizey = (nYI == nyNum - 1) ? (height - 1) % batchsize + 1 : batchsize;

            imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands * sizeof(GByte), pafsizex * bands * sizeof(GByte), 1 * sizeof(GByte));

            for (int i = 0; i < pafsizex; i++) {
                for (int j = 0; j < pafsizey; j++) {
                    int offset = (j * pafsizex + i) * bands;
                    if (value_isnot_zero(ppafScan[offset]) || value_isnot_zero(ppafScan[offset + 1]) || value_isnot_zero(ppafScan[offset + 2])) {
                        pixel_num++;
                        B_mean_ptr += ppafScan[offset + 2];
                        G_mean_ptr += ppafScan[offset + 1];
                        R_mean_ptr += ppafScan[offset];
                    }
                }
            }
        }
    }

    if (pixel_num > 0) { B_mean_ptr /= pixel_num; G_mean_ptr /= pixel_num; R_mean_ptr /= pixel_num; }

    // 第二遍：求结构图标准差
    for (int nYI = 0; nYI < nyNum; nYI++) {
        for (int nXI = 0; nXI < nxNum; nXI++) {
            pafsizex = (nXI == nxNum - 1) ? (width - 1) % batchsize + 1 : batchsize;
            pafsizey = (nYI == nyNum - 1) ? (height - 1) % batchsize + 1 : batchsize;

            imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands * sizeof(GByte), pafsizex * bands * sizeof(GByte), 1 * sizeof(GByte));

            for (int i = 0; i < pafsizex; i++) {
                for (int j = 0; j < pafsizey; j++) {
                    int offset = (j * pafsizex + i) * bands;
                    if (value_isnot_zero(ppafScan[offset]) || value_isnot_zero(ppafScan[offset + 1]) || value_isnot_zero(ppafScan[offset + 2])) {
                        B_std_ptr += pow(ppafScan[offset + 2] - B_mean_ptr, 2);
                        G_std_ptr += pow(ppafScan[offset + 1] - G_mean_ptr, 2);
                        R_std_ptr += pow(ppafScan[offset] - R_mean_ptr, 2);
                    }
                }
            }
        }
    }

    if (pixel_num > 0) { B_std_ptr = sqrt(B_std_ptr / pixel_num); G_std_ptr = sqrt(G_std_ptr / pixel_num); R_std_ptr = sqrt(R_std_ptr / pixel_num); }

    // 第三遍：匀色应用与直接写入
    GDALDriver* pDriver = GetGDALDriverManager()->GetDriverByName("GTIFF");
    GDALDataset* dataset_out = pDriver->Create(Path_out.c_str(), width, height, bands, deepth, NULL);
    
    if (dataset_out) {
        double adfGeoTransform[6];
        if (imageDataset->GetGeoTransform(adfGeoTransform) == CE_None) { dataset_out->SetGeoTransform(adfGeoTransform); }
        dataset_out->SetProjection(imageDataset->GetProjectionRef());
    }

    for (int nYI = 0; nYI < nyNum; nYI++) {
        for (int nXI = 0; nXI < nxNum; nXI++) {
            pafsizex = (nXI == nxNum - 1) ? (width - 1) % batchsize + 1 : batchsize;
            pafsizey = (nYI == nyNum - 1) ? (height - 1) % batchsize + 1 : batchsize;

            imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands * sizeof(GByte), pafsizex * bands * sizeof(GByte), 1 * sizeof(GByte));

            for (int i = 0; i < pafsizex; i++) {
                for (int j = 0; j < pafsizey; j++) {
                    int offset = (j * pafsizex + i) * bands;
                    if (value_isnot_zero(ppafScan[offset]) || value_isnot_zero(ppafScan[offset + 1]) || value_isnot_zero(ppafScan[offset + 2])) {
                        
                        float b_val = (float)colorbalance(ppafScan[offset + 2], B_mean_target, B_mean_ptr, B_std_target, B_std_ptr);
                        float g_val = (float)colorbalance(ppafScan[offset + 1], G_mean_target, G_mean_ptr, G_std_target, G_std_ptr);
                        float r_val = (float)colorbalance(ppafScan[offset], R_mean_target, R_mean_ptr, R_std_target, R_std_ptr);

                        Threshold_processing(&b_val);
                        Threshold_processing(&g_val);
                        Threshold_processing(&r_val);

                        ppafScan[offset + 2] = (GByte)b_val;
                        ppafScan[offset + 1] = (GByte)g_val;
                        ppafScan[offset] = (GByte)r_val;
                    }
                }
            }
            dataset_out->RasterIO(GF_Write, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte, bands, nullptr, bands * sizeof(GByte), pafsizex * bands * sizeof(GByte), 1 * sizeof(GByte));
        }
    }

    GDALClose((GDALDatasetH)imageDataset);
    GDALClose((GDALDatasetH)dataset_out);
    delete[] ppafScan;

    return 0;
}