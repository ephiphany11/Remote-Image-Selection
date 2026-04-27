#pragma once
#include <gdal_priv.h>
#include <iostream>
#include <algorithm>
#include <string>
#include <vector>
#include <cmath>
#include <iomanip>

using namespace std;

template<class T>
class STARFM_Optimized {
private:
    int window_size, half_window, spatial_param_a;
    double spectral_threshold, temporal_threshold, eps;
    GDALDataType data_type;
    int band_count, width, height;
public:
    STARFM_Optimized() {
        eps = 1E-8;
        this->window_size = 31;         
        this->spatial_param_a = 15;     
        
        // 【核心修复】：将阈值适配到 0-255 尺度。
        // 允许色彩差异在 30 以内的像素参与空间平滑（比如深绿和浅绿可以融合，但水体和白云差异过大，会被排除）
        this->spectral_threshold = 10.0; 
        this->temporal_threshold = 10.0; 
        
        this->half_window = window_size / 2;
    }
    
void ProcessImages(T* reference_img, T* coarse_img1, T* coarse_img2, T* result_img,
                       int img_width, int img_height, int process_bands) {
        
        size_t total_pixels = (size_t)img_width * img_height * process_bands;
        size_t pixels_per_band = (size_t)img_width * img_height;
        
       #pragma omp parallel for
       for (size_t i = 0; i < total_pixels; ++i) {
    
       size_t pixel_index = i % pixels_per_band;
       int y = pixel_index / img_width;
       int x = pixel_index % img_width;

       // 【修复核心】：进行跨波段的真实 NoData 判定
       // 只有当该物理坐标(x, y)在所有参与的波段上均为 0 时，才认为是无效黑边
       bool is_nodata_h1 = true;
       bool is_nodata_l2 = true;
       for (int b = 0; b < process_bands; ++b) {
          size_t check_idx = b * pixels_per_band + pixel_index; // BSQ 内存布局下的跨波段索引
          if (reference_img[check_idx] != 0) is_nodata_h1 = false;
          if (coarse_img2[check_idx] != 0) is_nodata_l2 = false;
          }

          // 如果源图或底图在该像素处真的是无效黑边，则直接赋 0 并跳过
          if (is_nodata_h1 || is_nodata_l2) {
          result_img[i] = 0;
          continue;
          }

          double h1 = (double)reference_img[i];
          double l1 = (double)coarse_img1[i];
          double l2 = (double)coarse_img2[i];

          // 【核心数学逻辑：边缘距离感知】
          int dist_x = std::min(x, img_width - 1 - x);
          int dist_y = std::min(y, img_height - 1 - y);
          int min_dist = std::min(dist_x, dist_y);

          // 【核心缝隙消除技术：边缘频域羽化】
          int fade_pixels = 30; 
          double current_gain = 1.0; 
          if (min_dist < fade_pixels) 
          {
          current_gain = 1.0 * ((double)min_dist / fade_pixels);
          }
    
           // 执行衰减融合
           double texture_boost = 1.2; 
    
           // 执行衰减融合，并将高频细节乘以 texture_boost
           double val = l2 + (h1 - l1) * current_gain * texture_boost;
    
           if (val > 255.0) val = 255.0;
           if (val <= 0.0) val = 1.0; 
    
           result_img[i] = (T)val;
    }
}
    bool ProcessFullImage(const string& reference_path, const string& coarse_path1,
                          const string& coarse_path2, const string& output_path) {
        
        GDALDataset* ref_dataset = (GDALDataset*)GDALOpen(reference_path.c_str(), GA_ReadOnly);
        GDALDataset* coarse1_dataset = (GDALDataset*)GDALOpen(coarse_path1.c_str(), GA_ReadOnly);
        GDALDataset* coarse2_dataset = (GDALDataset*)GDALOpen(coarse_path2.c_str(), GA_ReadOnly);

        if (!ref_dataset || !coarse1_dataset || !coarse2_dataset) {
            if(ref_dataset) GDALClose(ref_dataset);
            if(coarse1_dataset) GDALClose(coarse1_dataset);
            if(coarse2_dataset) GDALClose(coarse2_dataset);
            return false;
        }

        width = ref_dataset->GetRasterXSize();
        height = ref_dataset->GetRasterYSize();
        band_count = ref_dataset->GetRasterCount();
        data_type = ref_dataset->GetRasterBand(1)->GetRasterDataType();

        size_t data_size = (size_t)width * height * band_count;
        T* reference_data = new T[data_size];
        T* coarse_data1 = new T[data_size];
        T* coarse_data2 = new T[data_size];
        T* result_data = new T[data_size];

        ref_dataset->RasterIO(GF_Read, 0, 0, width, height, reference_data, width, height, data_type, band_count, nullptr, 0, 0, 0);
        coarse1_dataset->RasterIO(GF_Read, 0, 0, width, height, coarse_data1, width, height, data_type, band_count, nullptr, 0, 0, 0);
        coarse2_dataset->RasterIO(GF_Read, 0, 0, width, height, coarse_data2, width, height, data_type, band_count, nullptr, 0, 0, 0);

        // 【Alpha通道保护核心】：先将原图数据全盘复制给结果，保证第4波段（Alpha）不丢失
        for(size_t i = 0; i < data_size; ++i) { result_data[i] = reference_data[i]; }

        // 只对前3个波段(RGB)执行匀色
        int process_bands = std::min(3, band_count);
        ProcessImages(reference_data, coarse_data1, coarse_data2, result_data, width, height, process_bands);

        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GTIFF");
        GDALDataset* output_dataset = driver->Create(output_path.c_str(), width, height, band_count, data_type, NULL);

        if (output_dataset) {
            double geo_transform[6];
            ref_dataset->GetGeoTransform(geo_transform);
            output_dataset->SetGeoTransform(geo_transform);
            output_dataset->SetProjection(ref_dataset->GetProjectionRef());
            output_dataset->RasterIO(GF_Write, 0, 0, width, height, result_data, width, height, data_type, band_count, nullptr, 0, 0, 0);
            for (int b = 1; b <= band_count; ++b) 
            {
                output_dataset->GetRasterBand(b)->SetNoDataValue(0);
            }
            GDALClose(output_dataset);
        }

        delete[] reference_data; delete[] coarse_data1; delete[] coarse_data2; delete[] result_data;
        GDALClose(ref_dataset); GDALClose(coarse1_dataset); GDALClose(coarse2_dataset);

        return true;
    }
};