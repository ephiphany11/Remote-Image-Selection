#pragma once
#include <vector>
#include <string>
#include "Algorithm/Selection/ImageMetadata.h"
#include "Algorithm/Selection/AdaptiveGridManager.h" 

namespace RSPIP {
namespace Algorithm {
namespace Selection {

class UcsTileSelection {
public:
    static void RunSearch(std::vector<GridCell>& grids, 
                          const std::vector<ImageMetadata>& candidates, 
                          const std::string& toiDate);

private:
    static int CalculateDaysDiff(const std::string& date1, const std::string& date2);
};

}
}
}