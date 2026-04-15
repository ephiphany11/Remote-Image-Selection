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
        this->window_size = 3;          
        this->spatial_param_a = 1;      
        this->spectral_threshold = 0.5; 
        this->temporal_threshold = 0.1; 
        this->half_window = window_size / 2;
    }

    void ProcessImages(T* reference_img, T* coarse_img1, T* coarse_img2, T* result_img,
                       int img_width, int img_height, int process_bands) {
        
        vector<double> spectral_weights(window_size * window_size, 0.0);
        vector<double> temporal_weights(window_size * window_size, 0.0);
        vector<double> distance_weights(window_size * window_size, 0.0);
        vector<double> combined_weights(window_size * window_size, 0.0);

        for (int i = 0; i < img_height; ++i) {
            for (int j = 0; j < img_width; ++j) {
                // 注意这里只处理前 3 个波段 (RGB)
                for (int n = 0; n < process_bands; ++n) {
                    size_t center_index = n * img_width * img_height + i * img_width + j;

                    fill(spectral_weights.begin(), spectral_weights.end(), 0.0);
                    fill(temporal_weights.begin(), temporal_weights.end(), 0.0);
                    fill(distance_weights.begin(), distance_weights.end(), 0.0);
                    fill(combined_weights.begin(), combined_weights.end(), 0.0);

                    double weight_sum = 0.0;
                    double weighted_prediction = 0.0;
                    int valid_neighbors = 0;

                    for (int wi = 0; wi < window_size; ++wi) {
                        for (int wj = 0; wj < window_size; ++wj) {
                            int i_actual = max(0, min(img_height - 1, i + wi - half_window));
                            int j_actual = max(0, min(img_width - 1, j + wj - half_window));

                            size_t img_index = n * img_width * img_height + i_actual * img_width + j_actual;
                            size_t win_index = wi * window_size + wj;

                            spectral_weights[win_index] = abs((double)reference_img[img_index] - (double)coarse_img1[img_index]);
                            temporal_weights[win_index] = abs((double)coarse_img1[img_index] - (double)coarse_img2[img_index]);

                            double distance = sqrt((wi - half_window) * (wi - half_window) + (wj - half_window) * (wj - half_window));
                            distance_weights[win_index] = 1.0 / (1.0 + distance / spatial_param_a);

                            double spec_similarity = 1.0 / (1.0 + spectral_weights[win_index] / spectral_threshold);
                            double temp_similarity = 1.0 / (1.0 + temporal_weights[win_index] / temporal_threshold);

                            combined_weights[win_index] = spec_similarity * temp_similarity * distance_weights[win_index];

                            if (spectral_weights[win_index] <= spectral_threshold && temporal_weights[win_index] <= temporal_threshold) {
                                double prediction = (double)coarse_img2[img_index] + ((double)reference_img[img_index] - (double)coarse_img1[img_index]);
                                weighted_prediction += combined_weights[win_index] * prediction;
                                weight_sum += combined_weights[win_index];
                                valid_neighbors++;
                            }
                        }
                    }

                    if (weight_sum > eps && valid_neighbors > 0) {
                        double final_value = max(0.0, min(255.0, weighted_prediction / weight_sum));
                        result_img[center_index] = (T)final_value;
                    } else {
                        double simple_prediction = max(0.0, min(255.0, (double)coarse_img2[center_index] + ((double)reference_img[center_index] - (double)coarse_img1[center_index])));
                        result_img[center_index] = (T)simple_prediction;
                    }
                }
            }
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
            GDALClose(output_dataset);
        }

        delete[] reference_data; delete[] coarse_data1; delete[] coarse_data2; delete[] result_data;
        GDALClose(ref_dataset); GDALClose(coarse1_dataset); GDALClose(coarse2_dataset);

        return true;
    }
};