#include "Algorithm/Selection/SelectionAlgorithmBase.h"
#include "Algorithm/Selection/MetadataExtractor.h"
#include "Util/SuperDebug.hpp"
#include <gdal_priv.h>
#include <ogrsf_frmts.h>
#include <ogr_geometry.h>
#include <ogr_api.h>
#include <algorithm>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

SelectionAlgorithmBase::SelectionAlgorithmBase(const std::vector<std::string>& allFiles, const std::string& roiWkt)
    : _AllFiles(allFiles), _RoiWkt(roiWkt), _RoiGeometry(nullptr), _RoiArea(0.0) {
    _InitROI();
}

SelectionAlgorithmBase::~SelectionAlgorithmBase() {
    if (_RoiGeometry) {
        ::OGRGeometryFactory::destroyGeometry(_RoiGeometry);
        _RoiGeometry = nullptr;
    }
}

void SelectionAlgorithmBase::_InitROI() {
    if (_RoiWkt.empty()) {
        SuperDebug::Warn("未输入 ROI，跳过过滤。");
        return;
    }

    GDALDataset* poDS = (GDALDataset*) GDALOpenEx(_RoiWkt.c_str(), GDAL_OF_VECTOR, nullptr, nullptr, nullptr);
    if (poDS) {
        OGRLayer* poLayer = poDS->GetLayer(0);
        if (poLayer) {
            poLayer->ResetReading();
            OGRFeature* poFeature;
            ::OGRGeometry* mergedGeom = nullptr;
            
            while ((poFeature = poLayer->GetNextFeature()) != nullptr) {
                if (poFeature->GetGeometryRef()) {
                    if (!mergedGeom) {
                        mergedGeom = poFeature->GetGeometryRef()->clone();
                    } else {
                        ::OGRGeometry* temp = mergedGeom->Union(poFeature->GetGeometryRef());
                        if (temp) {
                            ::OGRGeometryFactory::destroyGeometry(mergedGeom);
                            mergedGeom = temp;
                        } else {
                            SuperDebug::Warn("ROI 局部几何合并失败，已跳过该要素。");
                        }
                    }
                }
                OGRFeature::DestroyFeature(poFeature);
            }
            _RoiGeometry = mergedGeom;

            if (_RoiGeometry && poLayer->GetSpatialRef()) {
                OGRSpatialReference targetSRS;
                targetSRS.importFromEPSG(4326);
                targetSRS.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                
                // 克隆源坐标系并统一轴序后再做比较，防止 GDAL 误判导致坐标翻转
                OGRSpatialReference* sourceSRS = poLayer->GetSpatialRef()->Clone();
                sourceSRS->SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                
                if (!sourceSRS->IsSame(&targetSRS)) {
                    OGRCoordinateTransformation* transform = OGRCreateCoordinateTransformation(sourceSRS, &targetSRS);
                    if (transform) {
                        if (_RoiGeometry->transform(transform) != OGRERR_NONE) {
                            SuperDebug::Error("ROI 坐标系转为 WGS84 失败，已退化为无 ROI 模式！");
                            ::OGRGeometryFactory::destroyGeometry(_RoiGeometry);
                            _RoiGeometry = nullptr;
                            _RoiArea = 0.0;
                        }
                        OGRCoordinateTransformation::DestroyCT(transform);
                    } else {
                        SuperDebug::Error("无法创建 ROI 坐标转换对象，已退化为无 ROI 模式！");
                        ::OGRGeometryFactory::destroyGeometry(_RoiGeometry);
                        _RoiGeometry = nullptr;
                        _RoiArea = 0.0;
                    }
                }
                sourceSRS->Release();
            }
        }
        GDALClose(poDS);
        if (_RoiGeometry) SuperDebug::Info("成功解析并统一 ROI 坐标系: {}", _RoiWkt);
        else SuperDebug::Error("文件已打开，但无法提取有效坐标。请检查 JSON 格式是否合法。");
    } else {
        if (::OGRGeometryFactory::createFromWkt(_RoiWkt.c_str(), nullptr, &_RoiGeometry) == OGRERR_NONE) {
            SuperDebug::Info("成功解析 ROI WKT 字符串 (默认视为 EPSG:4326)。");
        } else {
            SuperDebug::Error("ROI 解析失败：非合法文件路径或 WKT。");
        }
    }

    if (_RoiGeometry) _RoiArea = OGR_G_Area(_RoiGeometry);
}

void SelectionAlgorithmBase::_LoadMetadata() {
    _Candidates.clear();
    _Candidates.reserve(_AllFiles.size());

#pragma omp parallel for if(Config.EnableParallel)
    for (int i = 0; i < (int)_AllFiles.size(); ++i) {
        ImageMetadata meta = MetadataExtractor::Extract(_AllFiles[i]);
#pragma omp critical
        {
            if (_IsValidMetadata(meta)) {
                _Candidates.push_back(std::move(meta));
            }
        }
    }
}

bool SelectionAlgorithmBase::_IsValidMetadata(const ImageMetadata& meta) const {
    return meta.footprint != nullptr;
}

void SelectionAlgorithmBase::_FilterByScore() {
    auto it = std::remove_if(_Candidates.begin(), _Candidates.end(),
        [this](const ImageMetadata& meta) {
            return meta.score < Config.MinScoreThreshold; 
        });
    _Candidates.erase(it, _Candidates.end());
}


void SelectionAlgorithmBase::_SortByScoreAndDate() {
    std::sort(_Candidates.begin(), _Candidates.end(), 
        [](const ImageMetadata& a, const ImageMetadata& b) {
            if (std::abs(a.score - b.score) > 0.05) {
                return a.score > b.score; 
            }
            return a.dateStr > b.dateStr;
        });
}

}
}
}