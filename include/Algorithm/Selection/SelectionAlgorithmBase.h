#pragma once
#include <string>
#include <vector>
#include "ImageMetadata.h"

class OGRGeometry;

namespace RSPIP {
namespace Algorithm {
namespace Selection {

struct SelectionConfig {
    double MinScoreThreshold = 0.4;     
    double MinContributionRatio = 0.15; 
    bool EnableParallel = true;         
    int MaxSelectedImages = 100;        
};

// 【新增】专门用于向外层（main函数）传递丰富信息的结构体
struct SelectionResult {
    std::string filePath;
    std::string fileName;
    double score;         // 综合得分
    double cloudPercent;  // 云覆盖率
    double roiCoverage;   // ROI覆盖度
    double contribution;  // 新增面积贡献度
};

class SelectionAlgorithmBase {
public:
    SelectionAlgorithmBase(const std::vector<std::string>& allFiles, const std::string& roiWkt);
    virtual ~SelectionAlgorithmBase();

    // 接口变更为返回 SelectionResult 集合
    virtual std::vector<SelectionResult> Execute() = 0;

    SelectionConfig Config;

protected:
    std::vector<std::string> _AllFiles;
    std::string _RoiWkt;
    std::vector<ImageMetadata> _Candidates;
    
    ::OGRGeometry* _RoiGeometry;
    double _RoiArea;

    void _LoadMetadata();
    void _InitROI();
    void _FilterByScore();          
    void _FilterByROI();            
    void _SortByScoreAndDate();     
    
    bool _IsValidMetadata(const ImageMetadata& meta) const;
};

}
}
}