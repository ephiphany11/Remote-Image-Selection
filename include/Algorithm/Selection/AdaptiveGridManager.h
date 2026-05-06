#pragma once
#include <vector>
#include <string>
#include "Algorithm/Selection/ImageMetadata.h"

namespace RSPIP {
namespace Algorithm {
namespace Selection {

struct GridCell {
    int id;// 网格ID
    double minX, maxX, minY, maxY; 
    bool isTarget;
    bool isCovered;         
    int bestImageIdx;       
    double bestClearRatio;  
};

class AdaptiveGridManager {
public:
    AdaptiveGridManager(double gridPhysicalSize);
    std::vector<GridCell>& GetMutableGrids() { return m_grids; }
    bool GenerateGrids(const std::string& roiPath);
    bool GenerateGridsFromBounds(double minX, double maxX, double minY, double maxY);
    void OptimizeSelection(const std::vector<ImageMetadata>& candidates);
    std::vector<std::string> GetSelectedImages(const std::vector<ImageMetadata>& candidates) const;
    bool ExportGridToGeoJSON(const std::string& outPath, const std::vector<ImageMetadata>& candidates) const;
    bool ExportGridToShapefile(const std::string& outPath, const std::vector<ImageMetadata>& candidates) const;

private:
    double m_gridSize;
    std::vector<GridCell> m_grids;
    bool IsGridInGeometry(const GridCell& grid, void* ogrGeometry);
};

}
}
}