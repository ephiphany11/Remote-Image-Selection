#pragma once
#include <cmath>
#include <gdal_priv.h>
#include <string>
#include <vector>
#include <fstream> 
#include <iostream>
#include <cstdio> 
#include <filesystem>

using namespace std;

int colorbalance_image2image_RGB(string RootPath1, string RootPath2, string RootPath3);

//RGB2Lab Lab2RGB
const float param_13 = 1.0f / 3.0f;
const float param_16116 = 16.0f / 116.0f;
const float Xn = 0.950456f;
const float Yn = 1.0f;
const float Zn = 1.088754f;
void RegisterGDAL()// 注册GDAL
{
	GDALAllRegister();
	CPLSetConfigOption("SHAPE_ENCODING", "UTF-8");//避免乱码
	CPLSetConfigOption("GDAL_FILENAME_IS_UTF8", "NO");// 支持中文路径
	CPLSetConfigOption("PROJ_LIB", "C:/vcpkg/installed/x64-windows/share/proj");
}
void Threshold_processing(float *x)
{
	if (*x<0)
	{
		*x = 1;
	}
	if (*x>255)
	{
		*x = 254;
	}
}
struct BGR//定义结构体
{
	float blue;
	float green;
	float red;
};
BGR bgr2hsv(BGR *pixel)
{
	float b = pixel->blue, g = pixel->green, r = pixel->red;
	float max, min, tmp;
	BGR hsv_ptr;
	float h = 0, s = 0, v = 0, f_tmp = 0;
	tmp = b>g ? b : g;
	max = tmp>r ? tmp : r;//取得最大值
	tmp = b>g ? g : b;
	min = tmp>r ? r : tmp;//取得最小值
	if (max == min)
		goto here;
	h = r - g;
	s = r - b;
	v = g - b;
	f_tmp = acos((h + s) / 2 / sqrt(h*h + s*v)) * 180 / 3.1415926;
	if (b <= g)
		h = f_tmp;
	else h = 360 - f_tmp;
here:
	s = (max - min) / static_cast<float>(max);//s
	v = max / 255.0;//v


	hsv_ptr.blue = h;
	hsv_ptr.green = s * 255;
	hsv_ptr.red = v * 255;
	return hsv_ptr;
}
BGR hsv2rgb(BGR *pixel)
{
	int i;
	double h, s, v;
	BGR rgb_ptr;
	h = pixel->blue;
	s = pixel->green * 100 / 255;
	v = pixel->red * 100 / 255;

	float RGB_min, RGB_max;
	RGB_max = v*2.55f;
	RGB_min = RGB_max*(100 - s) / 100.0f;

	i = h / 60;
	int difs; // factorial part of h
	difs = h - (i * 60);
	// RGB adjustment amount by hue
	float RGB_Adj = (RGB_max - RGB_min)*difs / 60.0f;

	switch (i) {
	case 0:
		rgb_ptr.red = RGB_max;
		rgb_ptr.green = RGB_min + RGB_Adj;
		rgb_ptr.blue = RGB_min;
		break;
	case 1:
		rgb_ptr.red = RGB_max - RGB_Adj;
		rgb_ptr.green = RGB_max;
		rgb_ptr.blue = RGB_min;
		break;
	case 2:
		rgb_ptr.red = RGB_min;
		rgb_ptr.green = RGB_max;
		rgb_ptr.blue = RGB_min + RGB_Adj;
		break;
	case 3:
		rgb_ptr.red = RGB_min;
		rgb_ptr.green = RGB_max - RGB_Adj;
		rgb_ptr.blue = RGB_max;
		break;
	case 4:
		rgb_ptr.red = RGB_min + RGB_Adj;
		rgb_ptr.green = RGB_min;
		rgb_ptr.blue = RGB_max;
		break;
	default:		// case 5:
		rgb_ptr.red = RGB_max;
		rgb_ptr.green = RGB_min;
		rgb_ptr.blue = RGB_max - RGB_Adj;
		break;
	}
	return rgb_ptr;
}
BGR rgb2YCbCr(BGR *pixel)
{
	float b = pixel->blue, g = pixel->green, r = pixel->red;
	BGR YCbCr_ptr;
	YCbCr_ptr.blue = 0.299*r + 0.587*g + 0.114*b;
	YCbCr_ptr.green = -0.169*r - 0.331*g + 0.5*b + 128;
	YCbCr_ptr.red = 0.5*r - 0.419*g - 0.081*b + 128;
	return YCbCr_ptr;
}
BGR YCbCr2rgb(BGR *pixel)
{
	float Y = pixel->blue, Cb = pixel->green, Cr = pixel->red;
	BGR rgb_ptr;
	rgb_ptr.red = Y - 0.000927*(Cb - 128) + 1.401687*(Cr - 128);
	rgb_ptr.green = Y - 0.343695*(Cb - 128) - 0.714169*(Cr - 128);
	rgb_ptr.blue = Y + 1.77216*(Cb - 128) + 0.00099*(Cr - 128);
	return rgb_ptr;
}
BGR rgb2XYZ(BGR *pixel)
{
	float b = pixel->blue, g = pixel->green, r = pixel->red;
	BGR XYZ_ptr;
	XYZ_ptr.blue = 0.6370*r + 0.1446*g + 0.1689*b;
	XYZ_ptr.green = 0.2627*r + 0.6780*g + 0.0593*b ;
	XYZ_ptr.red =0*r + 0.0281*g + 1.0610*b;
	return XYZ_ptr;
}
BGR XYZ2rgb(BGR *pixel)
{
	float X = pixel->blue, Y = pixel->green, Z = pixel->red;
	BGR rgb_ptr;
	rgb_ptr.blue = 1.71650*X -0.3555*Y -0.25337*Z;
	rgb_ptr.green = -0.66662*X + 1.61644*Y + 0.01577*Z;
	rgb_ptr.red = 0.017655 * X -0.042810*Y + 0.942089*Z;
	return rgb_ptr;
}
float gamma(float x)
{
	return x>0.04045 ? powf((x + 0.055f) / 1.055f, 2.4f) : (x / 12.92);
};
float gamma_XYZ2RGB(float x)
{
	return x>0.0031308 ? (1.055f*powf(x, (1 / 2.4f)) - 0.055) : (x*12.92);
};
BGR RGB2Lab(BGR *pixel)
{
	float B = pixel->blue, G = pixel->green, R = pixel->red;
	float RR = gamma(R / 255.0);
	float GG = gamma(G / 255.0);
	float BB = gamma(B / 255.0);

	float X, Y, Z;
	float fX, fY, fZ;

	X = 0.4124564f * RR + 0.3575761f * GG + 0.1804375f * BB;
	Y = 0.2126729f * RR + 0.7151522f * GG + 0.0721750f * BB;
	Z = 0.0193339f * RR + 0.1191920f * GG + 0.9503041f * BB;
	BGR Lab_ptr;
	X /= (Xn);
	Y /= (Yn);
	Z /= (Zn);

	if (Y > 0.008856f)
		fY = pow(Y, param_13);
	else
		fY = 7.787f * Y + param_16116;

	if (X > 0.008856f)
		fX = pow(X, param_13);
	else
		fX = 7.787f * X + param_16116;

	if (Z > 0.008856)
		fZ = pow(Z, param_13);
	else
		fZ = 7.787f * Z + param_16116;

	Lab_ptr.red = 116.0f * fY - 16.0f;
	Lab_ptr.red = Lab_ptr.red > 0.0f ? Lab_ptr.red : 0.0f;
	Lab_ptr.green = 500.0f * (fX - fY);
	Lab_ptr.blue = 200.0f * (fY - fZ);
	return Lab_ptr;
}
BGR Lab2RGB(BGR *pixel)
{
	float b = pixel->blue, a = pixel->green, L = pixel->red;
	float fX, fY, fZ;
	float X, Y, Z;

	fY = (L + 16.0f) / 116.0;
	fX = a / 500.0f + fY;
	fZ = fY - b / 200.0f;

	if (powf(fY, 3.0)>0.008856)
		Y = powf(fY, 3.0);
	else
		Y = (fY - param_16116) / 7.787f;

	if (powf(fX, 3) > 0.008856)
		X = fX * fX * fX;
	else
		X = (fX - param_16116) / 7.787f;

	if (powf(fZ, 3.0) > 0.008856)
		Z = fZ * fZ * fZ;
	else
		Z = (fZ - param_16116) / 7.787f;

	(X) *= (Xn);
	(Y) *= (Yn);
	(Z) *= (Zn);
	BGR RGB_ptr;
	float RR, GG, BB;
	RR = 3.2404542f * X - 1.5371385f * Y - 0.4985314f * Z;
	GG = -0.9692660f * X + 1.8760108f * Y + 0.0415560f * Z;
	BB = 0.0556434f * X - 0.2040259f * Y + 1.0572252f * Z;

	RR = gamma_XYZ2RGB(RR) * 255;
	GG = gamma_XYZ2RGB(GG) * 255;
	BB = gamma_XYZ2RGB(BB) * 255;

	Threshold_processing(&RR);
	Threshold_processing(&GG);
	Threshold_processing(&BB);

	RGB_ptr.red = (unsigned char)RR;
	RGB_ptr.green = (unsigned char)GG;
	RGB_ptr.blue = (unsigned char)BB;

	return RGB_ptr;
}
bool value_isnot_zero(float x)
{
	if (abs(x) > 1e-6) return 1;
	else return 0;
}
double colorbalance(double x, double target_mean, double source_mean, double target_std, double source_std)//wallis公式
{
	return target_std / source_std*(x - source_mean) + target_mean;
}
inline void getFiles(std::string path, std::vector<std::string> &files, std::string format)
{
    // 使用 GDAL 内部自带的 VSI 文件系统 API 读取目录
    char **papszFiles = VSIReadDir(path.c_str());
    if (papszFiles == nullptr) {
        std::cout << "文件查找失败！\n";
        return;
    }

    int count = 0;
    for (int i = 0; papszFiles[i] != nullptr; ++i) {
        std::string fileName = papszFiles[i];
        
        // 忽略当前目录(.)和上级目录(..)
        if (fileName == "." || fileName == "..") continue;
        
        // 检查后缀名是否匹配 (例如 ".tif")
        if (fileName.size() >= format.size() && 
            fileName.compare(fileName.size() - format.size(), format.size(), format) == 0) {
            files.push_back(fileName);
            count++;
        }
    }
    
    // 释放 GDAL 字符串列表的内存
    CSLDestroy(papszFiles);

    if (count > 0) {
        std::cout << "查找到" << count << "个文件\n";
    } else {
        std::cout << "文件查找失败！\n";
    }
}

void GetRefPara_HSV(string RootPath, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *H_mean_target, double *S_mean_target, double *V_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *H_std_target, double *Cb_std_target, double *Cr_std_target)
//获取多幅参考影像的HSV均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *H_mean_target = 0, *S_mean_target = 0, *V_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *H_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();
	vector<string> Imagelist;
	getFiles(RootPath, Imagelist,"tif");
	for (int i = 0; i<Imagelist.size(); i++)
	{
		string Imagepath = RootPath+"\\"+Imagelist[i];
		GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

		int width = imageDataset->GetRasterXSize();
		int height = imageDataset->GetRasterYSize();
		int bands = imageDataset->GetRasterCount();
		GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
		int batchsize = 512;
		int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
		int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
		int pafsizex;                    //当前块宽度
		int pafsizey;                    //当前块高度
		GByte *ppafScan = new GByte[batchsize * batchsize * bands];

		GDALClose((GDALDatasetH)imageDataset);

		int pixel_num = 0;
		double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, S_mean_ptr = 0, S_std_ptr = 0, V_mean_ptr = 0, V_std_ptr = 0;

		for (int nYI = 0; nYI < nyNum; nYI++)
		{
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							pixel_num++;
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = bgr2hsv(&value_ptr);

							B_mean_ptr += value_ptr.blue;
							G_mean_ptr += value_ptr.green;
							R_mean_ptr += value_ptr.red;

							H_mean_ptr += hsv_ptr.blue;
							S_mean_ptr += hsv_ptr.green;
							V_mean_ptr += hsv_ptr.red;
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		}

		B_mean_ptr /= pixel_num;
		G_mean_ptr /= pixel_num;
		R_mean_ptr /= pixel_num;
		H_mean_ptr /= pixel_num;
		S_mean_ptr /= pixel_num;
		V_mean_ptr /= pixel_num;


		for (int nYI = 0; nYI<nyNum; nYI++)
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = bgr2hsv(&value_ptr);

							B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
							G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
							R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
							H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
							S_std_ptr += pow(hsv_ptr.green - S_mean_ptr, 2);
							V_std_ptr += pow(hsv_ptr.red - V_mean_ptr, 2);
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		B_std_ptr = sqrt(B_std_ptr / pixel_num);
		G_std_ptr = sqrt(G_std_ptr / pixel_num);
		R_std_ptr = sqrt(R_std_ptr / pixel_num);
		H_std_ptr = sqrt(H_std_ptr / pixel_num);
		S_std_ptr = sqrt(S_std_ptr / pixel_num);
		V_std_ptr = sqrt(V_std_ptr / pixel_num);

		int img_num = Imagelist.size();
		//int img_num=1;
		*B_mean_target += B_mean_ptr / img_num;
		*G_mean_target += G_mean_ptr / img_num;
		*R_mean_target += R_mean_ptr / img_num;
		*H_mean_target += H_mean_ptr / img_num;
		*S_mean_target += S_mean_ptr / img_num;
		*V_mean_target += V_mean_ptr / img_num;

		*B_std_target += B_std_ptr / img_num;
		*G_std_target += G_std_ptr / img_num;
		*R_std_target += R_std_ptr / img_num;
		*H_std_target += H_std_ptr / img_num;
		*Cb_std_target += S_std_ptr / img_num;
		*Cr_std_target += V_std_ptr / img_num;


		delete[] ppafScan;
		ppafScan = nullptr;

	}

}
void GetRefPara_HSV_single(string refpath, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *H_mean_target, double *S_mean_target, double *V_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *H_std_target, double *Cb_std_target, double *Cr_std_target)
//获取单幅参考影像的HSV均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *H_mean_target = 0, *S_mean_target = 0, *V_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *H_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, S_mean_ptr = 0, S_std_ptr = 0, V_mean_ptr = 0, V_std_ptr = 0;

	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						pixel_num++;
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = bgr2hsv(&value_ptr);

						B_mean_ptr += value_ptr.blue;
						G_mean_ptr += value_ptr.green;
						R_mean_ptr += value_ptr.red;

						H_mean_ptr += hsv_ptr.blue;
						S_mean_ptr += hsv_ptr.green;
						V_mean_ptr += hsv_ptr.red;
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}

	B_mean_ptr /= pixel_num;
	G_mean_ptr /= pixel_num;
	R_mean_ptr /= pixel_num;
	H_mean_ptr /= pixel_num;
	S_mean_ptr /= pixel_num;
	V_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = bgr2hsv(&value_ptr);

						B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
						G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
						R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
						H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
						S_std_ptr += pow(hsv_ptr.green - S_mean_ptr, 2);
						V_std_ptr += pow(hsv_ptr.red - V_mean_ptr, 2);
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	B_std_ptr = sqrt(B_std_ptr / pixel_num);
	G_std_ptr = sqrt(G_std_ptr / pixel_num);
	R_std_ptr = sqrt(R_std_ptr / pixel_num);
	H_std_ptr = sqrt(H_std_ptr / pixel_num);
	S_std_ptr = sqrt(S_std_ptr / pixel_num);
	V_std_ptr = sqrt(V_std_ptr / pixel_num);


	*B_mean_target += B_mean_ptr;
	*G_mean_target += G_mean_ptr;
	*R_mean_target += R_mean_ptr;
	*H_mean_target += H_mean_ptr;
	*S_mean_target += S_mean_ptr;
	*V_mean_target += V_mean_ptr;

	*B_std_target += B_std_ptr;
	*G_std_target += G_std_ptr;
	*R_std_target += R_std_ptr;
	*H_std_target += H_std_ptr;
	*Cb_std_target += S_std_ptr;
	*Cr_std_target += V_std_ptr;


	delete[] ppafScan;
	ppafScan = nullptr;


}
void GetRefPara_HSV_single_threshold(string refpath, int threshold_min, int threshold_max, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *H_mean_target, double *S_mean_target, double *V_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *H_std_target, double *Cb_std_target, double *Cr_std_target)
//获取单幅参考影像的规定灰度阈值内的HSV均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *H_mean_target = 0, *S_mean_target = 0, *V_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *H_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, S_mean_ptr = 0, S_std_ptr = 0, V_mean_ptr = 0, V_std_ptr = 0;

	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];
						if (value_ptr.red > threshold_min && value_ptr.red < threshold_max)
						{
							pixel_num++;

							BGR hsv_ptr = bgr2hsv(&value_ptr);

							B_mean_ptr += value_ptr.blue;
							G_mean_ptr += value_ptr.green;
							R_mean_ptr += value_ptr.red;

							H_mean_ptr += hsv_ptr.blue;
							S_mean_ptr += hsv_ptr.green;
							V_mean_ptr += hsv_ptr.red;
						}
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}

	B_mean_ptr /= pixel_num;
	G_mean_ptr /= pixel_num;
	R_mean_ptr /= pixel_num;
	H_mean_ptr /= pixel_num;
	S_mean_ptr /= pixel_num;
	V_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];
						if (value_ptr.red > threshold_min && value_ptr.red < threshold_max)
						{
							BGR hsv_ptr = bgr2hsv(&value_ptr);

							B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
							G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
							R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
							H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
							S_std_ptr += pow(hsv_ptr.green - S_mean_ptr, 2);
							V_std_ptr += pow(hsv_ptr.red - V_mean_ptr, 2);
						}
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	B_std_ptr = sqrt(B_std_ptr / pixel_num);
	G_std_ptr = sqrt(G_std_ptr / pixel_num);
	R_std_ptr = sqrt(R_std_ptr / pixel_num);
	H_std_ptr = sqrt(H_std_ptr / pixel_num);
	S_std_ptr = sqrt(S_std_ptr / pixel_num);
	V_std_ptr = sqrt(V_std_ptr / pixel_num);


	*B_mean_target += B_mean_ptr;
	*G_mean_target += G_mean_ptr;
	*R_mean_target += R_mean_ptr;
	*H_mean_target += H_mean_ptr;
	*S_mean_target += S_mean_ptr;
	*V_mean_target += V_mean_ptr;

	*B_std_target += B_std_ptr;
	*G_std_target += G_std_ptr;
	*R_std_target += R_std_ptr;
	*H_std_target += H_std_ptr;
	*Cb_std_target += S_std_ptr;
	*Cr_std_target += V_std_ptr;


	delete[] ppafScan;
	ppafScan = nullptr;


}
void GetRefPara_Lab_single_threshold(string refpath, int threshold_min, int threshold_max, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *H_mean_target, double *S_mean_target, double *V_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *H_std_target, double *Cb_std_target, double *Cr_std_target)
//获取单幅参考影像的规定灰度阈值内的Lab均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *H_mean_target = 0, *S_mean_target = 0, *V_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *H_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, S_mean_ptr = 0, S_std_ptr = 0, V_mean_ptr = 0, V_std_ptr = 0;

	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						if (value_ptr.red > threshold_min && value_ptr.red < threshold_max)
						{
							pixel_num++;
							BGR hsv_ptr = RGB2Lab(&value_ptr);

							B_mean_ptr += value_ptr.blue;
							G_mean_ptr += value_ptr.green;
							R_mean_ptr += value_ptr.red;

							H_mean_ptr += hsv_ptr.blue;
							S_mean_ptr += hsv_ptr.green;
							V_mean_ptr += hsv_ptr.red;
						}
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}

	B_mean_ptr /= pixel_num;
	G_mean_ptr /= pixel_num;
	R_mean_ptr /= pixel_num;
	H_mean_ptr /= pixel_num;
	S_mean_ptr /= pixel_num;
	V_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						if (value_ptr.red > threshold_min && value_ptr.red < threshold_max)
						{
							BGR hsv_ptr = RGB2Lab(&value_ptr);

							B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
							G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
							R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
							H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
							S_std_ptr += pow(hsv_ptr.green - S_mean_ptr, 2);
							V_std_ptr += pow(hsv_ptr.red - V_mean_ptr, 2);
						}
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	B_std_ptr = sqrt(B_std_ptr / pixel_num);
	G_std_ptr = sqrt(G_std_ptr / pixel_num);
	R_std_ptr = sqrt(R_std_ptr / pixel_num);
	H_std_ptr = sqrt(H_std_ptr / pixel_num);
	S_std_ptr = sqrt(S_std_ptr / pixel_num);
	V_std_ptr = sqrt(V_std_ptr / pixel_num);


	*B_mean_target += B_mean_ptr;
	*G_mean_target += G_mean_ptr;
	*R_mean_target += R_mean_ptr;
	*H_mean_target += H_mean_ptr;
	*S_mean_target += S_mean_ptr;
	*V_mean_target += V_mean_ptr;

	*B_std_target += B_std_ptr;
	*G_std_target += G_std_ptr;
	*R_std_target += R_std_ptr;
	*H_std_target += H_std_ptr;
	*Cb_std_target += S_std_ptr;
	*Cr_std_target += V_std_ptr;


	delete[] ppafScan;
	ppafScan = nullptr;
}
void GetRefPara_Lab_single(string refpath, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *H_mean_target, double *S_mean_target, double *V_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *H_std_target, double *Cb_std_target, double *Cr_std_target)
//获取单幅参考影像的HSV均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *H_mean_target = 0, *S_mean_target = 0, *V_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *H_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, S_mean_ptr = 0, S_std_ptr = 0, V_mean_ptr = 0, V_std_ptr = 0;

	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						pixel_num++;
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = RGB2Lab(&value_ptr);

						B_mean_ptr += value_ptr.blue;
						G_mean_ptr += value_ptr.green;
						R_mean_ptr += value_ptr.red;

						H_mean_ptr += hsv_ptr.blue;
						S_mean_ptr += hsv_ptr.green;
						V_mean_ptr += hsv_ptr.red;
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}

	B_mean_ptr /= pixel_num;
	G_mean_ptr /= pixel_num;
	R_mean_ptr /= pixel_num;
	H_mean_ptr /= pixel_num;
	S_mean_ptr /= pixel_num;
	V_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = RGB2Lab(&value_ptr);

						B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
						G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
						R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
						H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
						S_std_ptr += pow(hsv_ptr.green - S_mean_ptr, 2);
						V_std_ptr += pow(hsv_ptr.red - V_mean_ptr, 2);
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	B_std_ptr = sqrt(B_std_ptr / pixel_num);
	G_std_ptr = sqrt(G_std_ptr / pixel_num);
	R_std_ptr = sqrt(R_std_ptr / pixel_num);
	H_std_ptr = sqrt(H_std_ptr / pixel_num);
	S_std_ptr = sqrt(S_std_ptr / pixel_num);
	V_std_ptr = sqrt(V_std_ptr / pixel_num);


	*B_mean_target += B_mean_ptr;
	*G_mean_target += G_mean_ptr;
	*R_mean_target += R_mean_ptr;
	*H_mean_target += H_mean_ptr;
	*S_mean_target += S_mean_ptr;
	*V_mean_target += V_mean_ptr;

	*B_std_target += B_std_ptr;
	*G_std_target += G_std_ptr;
	*R_std_target += R_std_ptr;
	*H_std_target += H_std_ptr;
	*Cb_std_target += S_std_ptr;
	*Cr_std_target += V_std_ptr;


	delete[] ppafScan;
	ppafScan = nullptr;

}
void GetRefPara_YCbCr_single(string refpath, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *Y_mean_target, double *Cb_mean_target, double *Cr_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *Y_std_target, double *Cb_std_target, double *Cr_std_target)
//获取单幅参考影像的YCbCr均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *Y_mean_target = 0, *Cb_mean_target = 0, *Cr_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *Y_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, Cb_mean_ptr = 0, S_std_ptr = 0, Cr_mean_ptr = 0, V_std_ptr = 0;

	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						pixel_num++;
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = rgb2YCbCr(&value_ptr);

						B_mean_ptr += value_ptr.blue;
						G_mean_ptr += value_ptr.green;
						R_mean_ptr += value_ptr.red;

						H_mean_ptr += hsv_ptr.blue;
						Cb_mean_ptr += hsv_ptr.green;
						Cr_mean_ptr += hsv_ptr.red;
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}

	B_mean_ptr /= pixel_num;
	G_mean_ptr /= pixel_num;
	R_mean_ptr /= pixel_num;
	H_mean_ptr /= pixel_num;
	Cb_mean_ptr /= pixel_num;
	Cr_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = rgb2YCbCr(&value_ptr);

						B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
						G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
						R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
						H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
						S_std_ptr += pow(hsv_ptr.green - Cb_mean_ptr, 2);
						V_std_ptr += pow(hsv_ptr.red - Cr_mean_ptr, 2);
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	B_std_ptr = sqrt(B_std_ptr / pixel_num);
	G_std_ptr = sqrt(G_std_ptr / pixel_num);
	R_std_ptr = sqrt(R_std_ptr / pixel_num);
	H_std_ptr = sqrt(H_std_ptr / pixel_num);
	S_std_ptr = sqrt(S_std_ptr / pixel_num);
	V_std_ptr = sqrt(V_std_ptr / pixel_num);


	*B_mean_target += B_mean_ptr ;
	*G_mean_target += G_mean_ptr ;
	*R_mean_target += R_mean_ptr ;
	*Y_mean_target += H_mean_ptr ;
	*Cb_mean_target += Cb_mean_ptr ;
	*Cr_mean_target += Cr_mean_ptr ;

	*B_std_target += B_std_ptr ;
	*G_std_target += G_std_ptr ;
	*R_std_target += R_std_ptr ;
	*Y_std_target += H_std_ptr ;
	*Cb_std_target += S_std_ptr ;
	*Cr_std_target += V_std_ptr ;


	delete[] ppafScan;
	ppafScan = nullptr;

}
void GetRefPara_YCbCr_single_threshold(string refpath, int threshold_min, int threshold_max, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *Y_mean_target, double *Cb_mean_target, double *Cr_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *Y_std_target, double *Cb_std_target, double *Cr_std_target)
//获取单幅参考影像的规定灰度阈值内的YCbCr均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *Y_mean_target = 0, *Cb_mean_target = 0, *Cr_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *Y_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, Cb_mean_ptr = 0, S_std_ptr = 0, Cr_mean_ptr = 0, V_std_ptr = 0;

	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						if (value_ptr.red > threshold_min && value_ptr.red < threshold_max)
						{
							pixel_num++;
							BGR hsv_ptr = rgb2YCbCr(&value_ptr);

							B_mean_ptr += value_ptr.blue;
							G_mean_ptr += value_ptr.green;
							R_mean_ptr += value_ptr.red;

							H_mean_ptr += hsv_ptr.blue;
							Cb_mean_ptr += hsv_ptr.green;
							Cr_mean_ptr += hsv_ptr.red;
						}
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}

	B_mean_ptr /= pixel_num;
	G_mean_ptr /= pixel_num;
	R_mean_ptr /= pixel_num;
	H_mean_ptr /= pixel_num;
	Cb_mean_ptr /= pixel_num;
	Cr_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];
						if (value_ptr.red > threshold_min && value_ptr.red < threshold_max)
						{
							BGR hsv_ptr = rgb2YCbCr(&value_ptr);

							B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
							G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
							R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
							H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
							S_std_ptr += pow(hsv_ptr.green - Cb_mean_ptr, 2);
							V_std_ptr += pow(hsv_ptr.red - Cr_mean_ptr, 2);
						}
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	B_std_ptr = sqrt(B_std_ptr / pixel_num);
	G_std_ptr = sqrt(G_std_ptr / pixel_num);
	R_std_ptr = sqrt(R_std_ptr / pixel_num);
	H_std_ptr = sqrt(H_std_ptr / pixel_num);
	S_std_ptr = sqrt(S_std_ptr / pixel_num);
	V_std_ptr = sqrt(V_std_ptr / pixel_num);


	*B_mean_target += B_mean_ptr;
	*G_mean_target += G_mean_ptr;
	*R_mean_target += R_mean_ptr;
	*Y_mean_target += H_mean_ptr;
	*Cb_mean_target += Cb_mean_ptr;
	*Cr_mean_target += Cr_mean_ptr;

	*B_std_target += B_std_ptr;
	*G_std_target += G_std_ptr;
	*R_std_target += R_std_ptr;
	*Y_std_target += H_std_ptr;
	*Cb_std_target += S_std_ptr;
	*Cr_std_target += V_std_ptr;


	delete[] ppafScan;
	ppafScan = nullptr;

}
void GetRefPara_YCbCr(string RootPath, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *Y_mean_target, double *Cb_mean_target, double *Cr_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *Y_std_target, double *Cb_std_target, double *Cr_std_target)
//获取多幅参考影像的YCbCr均值方差参数
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *Y_mean_target = 0, *Cb_mean_target = 0, *Cr_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *Y_std_target = 0, *Cb_std_target = 0, *Cr_std_target = 0;
	RegisterGDAL();
	vector<string> Imagelist;
	getFiles(RootPath, Imagelist, "tif");
	for (int i = 0; i<Imagelist.size(); i++)
	{
		string Imagepath = RootPath + "\\" + Imagelist[i];
		GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

		int width = imageDataset->GetRasterXSize();
		int height = imageDataset->GetRasterYSize();
		int bands = imageDataset->GetRasterCount();
		GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
		int batchsize = 512;
		int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
		int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
		int pafsizex;                    //当前块宽度
		int pafsizey;                    //当前块高度
		GByte *ppafScan = new GByte[batchsize * batchsize * bands];

		GDALClose((GDALDatasetH)imageDataset);

		int pixel_num = 0;
		double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, Cb_mean_ptr = 0, S_std_ptr = 0, Cr_mean_ptr = 0, V_std_ptr = 0;

		for (int nYI = 0; nYI < nyNum; nYI++)
		{
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							pixel_num++;
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = rgb2YCbCr(&value_ptr);

							B_mean_ptr += value_ptr.blue;
							G_mean_ptr += value_ptr.green;
							R_mean_ptr += value_ptr.red;

							H_mean_ptr += hsv_ptr.blue;
							Cb_mean_ptr += hsv_ptr.green;
							Cr_mean_ptr += hsv_ptr.red;
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		}

		B_mean_ptr /= pixel_num;
		G_mean_ptr /= pixel_num;
		R_mean_ptr /= pixel_num;
		H_mean_ptr /= pixel_num;
		Cb_mean_ptr /= pixel_num;
		Cr_mean_ptr /= pixel_num;


		for (int nYI = 0; nYI<nyNum; nYI++)
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = rgb2YCbCr(&value_ptr);

							B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
							G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
							R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
							H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
							S_std_ptr += pow(hsv_ptr.green - Cb_mean_ptr, 2);
							V_std_ptr += pow(hsv_ptr.red - Cr_mean_ptr, 2);
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		B_std_ptr = sqrt(B_std_ptr / pixel_num);
		G_std_ptr = sqrt(G_std_ptr / pixel_num);
		R_std_ptr = sqrt(R_std_ptr / pixel_num);
		H_std_ptr = sqrt(H_std_ptr / pixel_num);
		S_std_ptr = sqrt(S_std_ptr / pixel_num);
		V_std_ptr = sqrt(V_std_ptr / pixel_num);

		int img_num = Imagelist.size();
		//int img_num=1;
		*B_mean_target += B_mean_ptr / img_num;
		*G_mean_target += G_mean_ptr / img_num;
		*R_mean_target += R_mean_ptr / img_num;
		*Y_mean_target += H_mean_ptr / img_num;
		*Cb_mean_target += Cb_mean_ptr / img_num;
		*Cr_mean_target += Cr_mean_ptr / img_num;

		*B_std_target += B_std_ptr / img_num;
		*G_std_target += G_std_ptr / img_num;
		*R_std_target += R_std_ptr / img_num;
		*Y_std_target += H_std_ptr / img_num;
		*Cb_std_target += S_std_ptr / img_num;
		*Cr_std_target += V_std_ptr / img_num;


		delete[] ppafScan;
		ppafScan = nullptr;

	}

}
void GetRefPara_XYZ(string RootPath, double *B_mean_target, double *G_mean_target, double *R_mean_target, double *X_mean_target, double *Y_mean_target, double *Z_mean_target, double *B_std_target, double *G_std_target, double *R_std_target, double *X_std_target, double *Y_std_target, double *Z_std_target)
{
	*B_mean_target = 0, *G_mean_target = 0, *R_mean_target = 0, *X_mean_target = 0, *Y_mean_target = 0, *Z_mean_target = 0, *B_std_target = 0, *G_std_target = 0, *R_std_target = 0, *X_std_target = 0, *Y_std_target = 0, *Z_std_target = 0;
	RegisterGDAL();
	vector<string> Imagelist;
	getFiles(RootPath, Imagelist, "tif");
	for (int i = 0; i<Imagelist.size(); i++)
	{
		string Imagepath = RootPath + "\\" + Imagelist[i];
		GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

		int width = imageDataset->GetRasterXSize();
		int height = imageDataset->GetRasterYSize();
		int bands = imageDataset->GetRasterCount();
		GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
		int batchsize = 512;
		int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
		int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
		int pafsizex;                    //当前块宽度
		int pafsizey;                    //当前块高度
		GByte *ppafScan = new GByte[batchsize * batchsize * bands];

		GDALClose((GDALDatasetH)imageDataset);

		int pixel_num = 0;
		double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, Cb_mean_ptr = 0, S_std_ptr = 0, Cr_mean_ptr = 0, V_std_ptr = 0;

		for (int nYI = 0; nYI < nyNum; nYI++)
		{
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							pixel_num++;
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = rgb2XYZ(&value_ptr);

							B_mean_ptr += value_ptr.blue;
							G_mean_ptr += value_ptr.green;
							R_mean_ptr += value_ptr.red;

							H_mean_ptr += hsv_ptr.blue;
							Cb_mean_ptr += hsv_ptr.green;
							Cr_mean_ptr += hsv_ptr.red;
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		}

		B_mean_ptr /= pixel_num;
		G_mean_ptr /= pixel_num;
		R_mean_ptr /= pixel_num;
		H_mean_ptr /= pixel_num;
		Cb_mean_ptr /= pixel_num;
		Cr_mean_ptr /= pixel_num;


		for (int nYI = 0; nYI<nyNum; nYI++)
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = rgb2XYZ(&value_ptr);

							B_std_ptr += pow(value_ptr.blue - B_mean_ptr, 2);
							G_std_ptr += pow(value_ptr.green - G_mean_ptr, 2);
							R_std_ptr += pow(value_ptr.red - R_mean_ptr, 2);
							H_std_ptr += pow(hsv_ptr.blue - H_mean_ptr, 2);
							S_std_ptr += pow(hsv_ptr.green - Cb_mean_ptr, 2);
							V_std_ptr += pow(hsv_ptr.red - Cr_mean_ptr, 2);
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		B_std_ptr = sqrt(B_std_ptr / pixel_num);
		G_std_ptr = sqrt(G_std_ptr / pixel_num);
		R_std_ptr = sqrt(R_std_ptr / pixel_num);
		H_std_ptr = sqrt(H_std_ptr / pixel_num);
		S_std_ptr = sqrt(S_std_ptr / pixel_num);
		V_std_ptr = sqrt(V_std_ptr / pixel_num);

		int img_num = Imagelist.size();
		//int img_num=1;
		*B_mean_target += B_mean_ptr / img_num;
		*G_mean_target += G_mean_ptr / img_num;
		*R_mean_target += R_mean_ptr / img_num;
		*X_mean_target += H_mean_ptr / img_num;
		*Y_mean_target += Cb_mean_ptr / img_num;
		*Z_mean_target += Cr_mean_ptr / img_num;

		*B_std_target += B_std_ptr / img_num;
		*G_std_target += G_std_ptr / img_num;
		*R_std_target += R_std_ptr / img_num;
		*X_std_target += H_std_ptr / img_num;
		*Y_std_target += S_std_ptr / img_num;
		*Z_std_target += V_std_ptr / img_num;


		delete[] ppafScan;
		ppafScan = nullptr;

	}

}
void GetH_MeanStd(string RootPath, double *H_MeanStd)
{
	RegisterGDAL();
	vector<string> Imagelist;
	getFiles(RootPath, Imagelist, "tif");
	vector<double> H_mean;
	for (int i = 0; i<Imagelist.size(); i++)
	{
		string Imagepath = RootPath + "\\" + Imagelist[i];
		GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

		int width = imageDataset->GetRasterXSize();
		int height = imageDataset->GetRasterYSize();
		int bands = imageDataset->GetRasterCount();
		GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
		int batchsize = 512;
		int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
		int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
		int pafsizex;                    //当前块宽度
		int pafsizey;                    //当前块高度
		GByte *ppafScan = new GByte[batchsize * batchsize * bands];

		GDALClose((GDALDatasetH)imageDataset);

		int pixel_num = 0;
		double B_mean_ptr = 0, B_std_ptr = 0, G_mean_ptr = 0, G_std_ptr = 0, R_mean_ptr = 0, R_std_ptr = 0, H_mean_ptr = 0, H_std_ptr = 0, S_mean_ptr = 0, S_std_ptr = 0, V_mean_ptr = 0, V_std_ptr = 0;

		for (int nYI = 0; nYI < nyNum; nYI++)
		{
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							pixel_num++;
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = bgr2hsv(&value_ptr);

							H_mean_ptr += hsv_ptr.blue;

						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		}

		H_mean_ptr /= pixel_num;


		H_mean.push_back(H_mean_ptr);

		delete[] ppafScan;
		ppafScan = nullptr;

	}
	double mean = 0, meanstd = 0;
	for (int i = 0; i < H_mean.size(); i++)
	{
		mean += H_mean[i] / H_mean.size();
	}
	for (int i = 0; i<H_mean.size(); i++)
	{
		meanstd += pow(H_mean[i] - mean, 2);
	}
	meanstd = sqrt(meanstd / H_mean.size());
	*H_MeanStd = meanstd;
}

void GetRefPara_perceived_lightness_single(string refpath, double *PL_mean_target, double *PL_std_target )
//获取单幅参考影像的感知亮度均值方差参数
{
	*PL_mean_target = 0, *PL_std_target = 0;
	RegisterGDAL();

	string Imagepath = refpath;
	GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

	int width = imageDataset->GetRasterXSize();
	int height = imageDataset->GetRasterYSize();
	int bands = imageDataset->GetRasterCount();
	GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
	int batchsize = 512;
	int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
	int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
	int pafsizex;                    //当前块宽度
	int pafsizey;                    //当前块高度
	GByte *ppafScan = new GByte[batchsize * batchsize * bands];

	GDALClose((GDALDatasetH)imageDataset);

	int pixel_num = 0;
	double PL_mean_ptr = 0, PL_std_ptr = 0;
	for (int nYI = 0; nYI < nyNum; nYI++)
	{
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						pixel_num++;
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = RGB2Lab(&value_ptr);

						double C = sqrt(pow(hsv_ptr.green, 2) + pow(hsv_ptr.red, 2));
						double h = atan(hsv_ptr.red / hsv_ptr.green);

						double q = 0.116*abs(sin((h - 90) / 2)) + 0.085;

						double PL = hsv_ptr.blue + (2.5 - 0.025*hsv_ptr.blue)*q*C;

						PL_mean_ptr += PL;
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	}
	PL_mean_ptr /= pixel_num;


	for (int nYI = 0; nYI<nyNum; nYI++)
		for (int nXI = 0; nXI < nxNum; nXI++)
		{
			GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
			pafsizex = batchsize;
			pafsizey = batchsize;
			//行列末尾小块处理
			if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
			if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
			//读取当前块数据
			imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
				bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

			for (int i = 0; i < pafsizex; i += 1)
			{
				for (int j = 0; j < pafsizey; j += 1)
				{
					if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
					{
						BGR value_ptr;

						value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
						value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
						value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

						BGR hsv_ptr = RGB2Lab(&value_ptr);

						double C = sqrt(pow(hsv_ptr.green, 2) + pow(hsv_ptr.red, 2));
						double h = atan(hsv_ptr.red / hsv_ptr.green);

						double q = 0.116*abs(sin((h - 90) / 2)) + 0.085;
						double PL = hsv_ptr.blue + (2.5 - 0.025*hsv_ptr.blue)*q*C;
						PL_std_ptr += pow(PL - PL_mean_ptr, 2);
					}
				}
			}
			GDALClose((GDALDatasetH)imageDataset);
		}
	PL_std_ptr = sqrt(PL_std_ptr / pixel_num);

	*PL_mean_target += PL_mean_ptr;
	*PL_std_target += PL_std_ptr;

	delete[] ppafScan;
	ppafScan = nullptr;


}
void GetRefPara_perceived_lightness(string RootPath, double *PL_mean_target, double *PL_std_target)
//获取多幅影像的感知亮度均值方差参数
{
	*PL_mean_target = 0, *PL_std_target = 0;
	RegisterGDAL();

	vector<string> Imagelist;
	getFiles(RootPath, Imagelist, "tiff");
	for (int i = 0; i < Imagelist.size(); i++)
	{
		string Imagepath = RootPath + "\\" + Imagelist[i];
		GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);

		int width = imageDataset->GetRasterXSize();
		int height = imageDataset->GetRasterYSize();
		int bands = imageDataset->GetRasterCount();
		GDALDataType deepth = imageDataset->GetRasterBand(1)->GetRasterDataType();
		int batchsize = 512;
		int nxNum = (width - 1) / batchsize + 1;//计算列方向上块数
		int nyNum = (height - 1) / batchsize + 1;//计算行方向块数
		int pafsizex;                    //当前块宽度
		int pafsizey;                    //当前块高度
		GByte *ppafScan = new GByte[batchsize * batchsize * bands];

		GDALClose((GDALDatasetH)imageDataset);

		int pixel_num = 0;
		double PL_mean_ptr = 0, PL_std_ptr = 0;

		for (int nYI = 0; nYI < nyNum; nYI++)
		{
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							pixel_num++;
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = RGB2Lab(&value_ptr);

							double C = sqrt(pow(hsv_ptr.green, 2) + pow(hsv_ptr.red, 2));
							double h = atan(hsv_ptr.red / hsv_ptr.green);

							double q = 0.116*abs(sin((h - 90) / 2)) + 0.085;

							double PL = hsv_ptr.blue + (2.5 - 0.025*hsv_ptr.blue)*q*C;

							PL_mean_ptr += PL;
						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		}

		PL_mean_ptr /= pixel_num;


		for (int nYI = 0; nYI < nyNum; nYI++)
			for (int nXI = 0; nXI < nxNum; nXI++)
			{
				GDALDataset* imageDataset = (GDALDataset*)GDALOpen(Imagepath.c_str(), GA_ReadOnly);
				pafsizex = batchsize;
				pafsizey = batchsize;
				//行列末尾小块处理
				if (nXI == nxNum - 1)pafsizex = (width - 1) % batchsize + 1;
				if (nYI == nyNum - 1)pafsizey = (height - 1) % batchsize + 1;
				//读取当前块数据
				imageDataset->RasterIO(GF_Read, nXI * batchsize, nYI * batchsize, pafsizex, pafsizey, ppafScan, pafsizex, pafsizey, GDT_Byte,
					bands, nullptr, bands * sizeof(GByte), pafsizex*bands * sizeof(GByte), 1 * sizeof(GByte));

				for (int i = 0; i < pafsizex; i += 1)
				{
					for (int j = 0; j < pafsizey; j += 1)
					{
						if (value_isnot_zero(ppafScan[(j*pafsizex + i)*bands]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 1]) || value_isnot_zero(ppafScan[(j*pafsizex + i)*bands + 2]))
						{
							BGR value_ptr;

							value_ptr.blue = ppafScan[(j*pafsizex + i)*bands + 2];
							value_ptr.green = ppafScan[(j*pafsizex + i)*bands + 1];
							value_ptr.red = ppafScan[(j*pafsizex + i)*bands];

							BGR hsv_ptr = RGB2Lab(&value_ptr);

							double C = sqrt(pow(hsv_ptr.green, 2) + pow(hsv_ptr.red, 2));
							double h = atan(hsv_ptr.red / hsv_ptr.green);

							double q = 0.116*abs(sin((h - 90) / 2)) + 0.085;

							double PL = hsv_ptr.blue + (2.5 - 0.025*hsv_ptr.blue)*q*C;

							PL_std_ptr += pow(PL - PL_mean_ptr, 2);

						}
					}
				}
				GDALClose((GDALDatasetH)imageDataset);
			}
		PL_std_ptr = sqrt(PL_std_ptr / pixel_num);

		int img_num = Imagelist.size();

		*PL_mean_target += PL_mean_ptr / img_num;

		*PL_std_target += PL_std_ptr / img_num;

		delete[] ppafScan;
		ppafScan = nullptr;
	}


}