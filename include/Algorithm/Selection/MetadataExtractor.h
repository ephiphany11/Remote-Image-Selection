#pragma once
#include "ImageMetadata.h"
#include <string>

class GDALDataset;
class OGRGeometry;

namespace RSPIP {
namespace Algorithm {
namespace Selection {

class MetadataExtractor {
public:
    static ImageMetadata Extract(const std::string& filePath);

private:
    static std::string ParseDate(const std::string& filename);
    static OGRGeometry* ExtractFootprint(GDALDataset* ds);
};

}
}
}