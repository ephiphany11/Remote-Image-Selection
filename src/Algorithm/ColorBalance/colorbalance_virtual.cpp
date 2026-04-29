#include <gdal_priv.h>
#include <opencv2/opencv.hpp>
#include <iostream>
#include <string>
#include <vector>
// 如果你的 tools.h 里有需要的宏或辅助函数，可以保留包含
// #include "Algorithm/ColorBalance/tools.h" 

using namespace std;
using namespace cv;

// ==============================================================================
// 核心统计算法：带掩膜(Mask)的局部均值与标准差计算 —— 归一化卷积
// 目的：在 O(1) 复杂度下求取局部统计量，且绝对排除 NoData (0值) 的污染
// ==============================================================================
static void computeMaskedLocalStats(const Mat& input, const Mat& mask, Mat& meanMap, Mat& stdMap, int winSize) {
    // 1. 计算局部有效权重总和: Sum(Mask)
    Mat maskSum;
    // BORDER_REFLECT 保证在瓦片边缘时，统计窗口会镜像读取内部数据，避免边缘发黑
    blur(mask, maskSum, Size(winSize, winSize), Point(-1, -1), BORDER_REFLECT);
    
    // 防止除以 0：将完全没有有效值的区域权重设为一个极小值
    max(maskSum, 0.0001f, maskSum); 

    // 2. 计算局部有效均值: E(X) = Sum(Input * Mask) / Sum(Mask)
    Mat maskedInput = input.mul(mask);
    Mat inputSum;
    blur(maskedInput, inputSum, Size(winSize, winSize), Point(-1, -1), BORDER_REFLECT);
    meanMap = inputSum / maskSum; 

    // 3. 计算局部有效平方的均值: E(X^2) = Sum(Input^2 * Mask) / Sum(Mask)
    Mat inputSq = input.mul(input);
    Mat maskedInputSq = inputSq.mul(mask);
    Mat inputSqSum;
    blur(maskedInputSq, inputSqSum, Size(winSize, winSize), Point(-1, -1), BORDER_REFLECT);
    Mat meanSqMap = inputSqSum / maskSum;

    // 4. 计算方差 V = E(X^2) - [E(X)]^2 并开根号
    Mat meanMapSq;
    multiply(meanMap, meanMap, meanMapSq);
    Mat varMap = meanSqMap - meanMapSq;
    
    // 防止浮点误差出现极小负数，导致 sqrt 崩溃
    max(varMap, 0.0f, varMap); 
    sqrt(varMap, stdMap);
}

// ==============================================================================
// 主调函数：执行自适应局部 Wallis 匀色
// ==============================================================================
int colorbalance_image2image_RGB(string RootPath1, string RootPath2, string RootPath3) {
    // RootPath1: L_t2 参考底图 (提供低频结构)
    // RootPath2: H_t1 源高分影像 (提供色彩和高频细节)
    
    GDALDataset* dsRefStruct = (GDALDataset*)GDALOpen(RootPath1.c_str(), GA_ReadOnly);
    GDALDataset* dsSrcColor  = (GDALDataset*)GDALOpen(RootPath2.c_str(), GA_ReadOnly);

    if (!dsRefStruct || !dsSrcColor) {
        cerr << "Error: 无法打开输入影像！" << endl;
        return -1;
    }

    int width = dsRefStruct->GetRasterXSize();
    int height = dsRefStruct->GetRasterYSize();
    int bands = dsRefStruct->GetRasterCount(); // 通常为 3 或 4
    GDALDataType depth = dsRefStruct->GetRasterBand(1)->GetRasterDataType();

    // 1. 将数据读入 OpenCV 矩阵 (按波段拆分存入 vector)
    vector<Mat> channelsRef(bands), channelsSrc(bands), channelsOut(bands);
    
    for (int b = 1; b <= bands; ++b) {
        channelsRef[b-1] = Mat(height, width, CV_8UC1);
        channelsSrc[b-1] = Mat(height, width, CV_8UC1);
        channelsOut[b-1] = Mat(height, width, CV_8UC1);
        
        dsRefStruct->GetRasterBand(b)->RasterIO(GF_Read, 0, 0, width, height, channelsRef[b-1].data, width, height, GDT_Byte, 0, 0);
        dsSrcColor->GetRasterBand(b)->RasterIO(GF_Read, 0, 0, width, height, channelsSrc[b-1].data, width, height, GDT_Byte, 0, 0);
    }

    // 2. 生成 NoData 掩膜 (Mask) 
    // 逻辑：如果 RGB 三个通道都为 0，则认为是 NoData (Mask = 0)，否则为有效区 (Mask = 1)
    Mat maskRef = Mat::zeros(height, width, CV_32FC1);
    Mat maskSrc = Mat::zeros(height, width, CV_32FC1);

    for (int y = 0; y < height; ++y) {
        uchar* pB_ref = channelsRef[0].ptr<uchar>(y); // 假设波段1是B
        uchar* pG_ref = channelsRef[1].ptr<uchar>(y); // 假设波段2是G
        uchar* pR_ref = channelsRef[2].ptr<uchar>(y); // 假设波段3是R
        float* pM_ref = maskRef.ptr<float>(y);

        uchar* pB_src = channelsSrc[0].ptr<uchar>(y);
        uchar* pG_src = channelsSrc[1].ptr<uchar>(y);
        uchar* pR_src = channelsSrc[2].ptr<uchar>(y);
        float* pM_src = maskSrc.ptr<float>(y);

        int tol = 2; // 引入极小容差，过滤掉重采样后变成 (0,1,0) 这种假黑边像元
        for (int x = 0; x < width; ++x) {
            if (pB_ref[x] > tol || pG_ref[x] > tol || pR_ref[x] > tol) pM_ref[x] = 1.0f;
            if (pB_src[x] > tol || pG_src[x] > tol || pR_src[x] > tol) pM_src[x] = 1.0f;
        }
    }

    // 3. 执行局部 Wallis 滤波
    int winSize = 101; // 建议值：101 ~ 301 的奇数。窗口越大，宏观色调越平滑；窗口越小，局部对比度越强。

    for (int c = 0; c < bands; ++c) {
        // 如果是 Alpha 波段 (第4波段)，直接透传底图的 Alpha，不参与匀色
        if (c == 3) {
            channelsRef[c].copyTo(channelsOut[c]);
            continue;
        }

        // 转为 32 位浮点型以保证精度
        Mat floatRef, floatSrc;
        channelsRef[c].convertTo(floatRef, CV_32FC1);
        channelsSrc[c].convertTo(floatSrc, CV_32FC1);

        Mat meanRef, stdRef, meanSrc, stdSrc;

        // 计算局部统计量
        computeMaskedLocalStats(floatRef, maskRef, meanRef, stdRef, winSize);
        computeMaskedLocalStats(floatSrc, maskSrc, meanSrc, stdSrc, winSize);

        // 计算增益 Gain = Std_Src / Std_Ref
        Mat gain;
        // 加上 0.01 防止纯色区域(方差为0)时出现除以 0 导致的 NaN
        divide(stdSrc, stdRef + 0.01f, gain); 
        
        // 【工程关键点】限制极端增益。防止局部噪点在对比度拉伸时爆炸
        // 通常增益限制在 0.3 到 3.0 之间
        min(gain, 3.0f, gain); 
        max(gain, 0.3f, gain);

        // 核心 Wallis 映射公式：Result = (Ref - Mean_Ref) * Gain + Mean_Src
        Mat diff = floatRef - meanRef;
        Mat result = diff.mul(gain) + meanSrc;

        // 还原 NoData 区域并截断溢出值
       for (int y = 0; y < height; ++y) {
            float* pRes = result.ptr<float>(y);
            
            // 【致命逻辑修正】：有效区掩膜必须由高分源影像决定，绝不能用底图！
            // 把原来的 float* pM = maskRef.ptr<float>(y); 改为：
            float* pM = maskSrc.ptr<float>(y); 
            
            uchar* pOut = channelsOut[c].ptr<uchar>(y);
            
            for (int x = 0; x < width; ++x) {
                if (pM[x] == 0.0f) {
                    pOut[x] = 0; // 只要源头是黑边，强制打回 0,0,0，保证其在 VRT 中绝对透明
                } else {
                    float val = pRes[x];
                    if (val > 255.0f) val = 255.0f;
                    if (val < 0.0f) val = 0.0f;
                    pOut[x] = (uchar)val;
                }
            }
        }
    }

    // 4. 将结果写入输出文件
    GDALDriver* pDriver = GetGDALDriverManager()->GetDriverByName("GTIFF");
    GDALDataset* datasetOut = pDriver->Create(RootPath3.c_str(), width, height, bands, depth, NULL);
    
    if (datasetOut) {
        double adfGeoTransform[6];
        if (dsRefStruct->GetGeoTransform(adfGeoTransform) == CE_None) {
            datasetOut->SetGeoTransform(adfGeoTransform);
        }
        datasetOut->SetProjection(dsRefStruct->GetProjectionRef());

        for (int b = 1; b <= bands; ++b) {
            datasetOut->GetRasterBand(b)->RasterIO(GF_Write, 0, 0, width, height, channelsOut[b-1].data, width, height, GDT_Byte, 0, 0);
        }
    } else {
        cerr << "Error: 无法创建输出文件！" << endl;
    }

    // 5. 释放资源
    GDALClose(dsRefStruct);
    GDALClose(dsSrcColor);
    if(datasetOut) GDALClose(datasetOut);

    return 0;
}