#include "Algorithm/Selection/ImageMetadata.h"
#include <ogr_geometry.h>

namespace RSPIP {
namespace Algorithm {
namespace Selection {

ImageMetadata::~ImageMetadata() {
    if (footprint) {
        ::OGRGeometryFactory::destroyGeometry(footprint);
        footprint = nullptr;
    }
}

ImageMetadata::ImageMetadata(ImageMetadata&& other) noexcept 
    : filePath(std::move(other.filePath)), 
      fileName(std::move(other.fileName)),
      dateStr(std::move(other.dateStr)),
            nativeProjWKT(std::move(other.nativeProjWKT)),
            footprint(other.footprint),
      score(other.score),
      cloudPercent(other.cloudPercent),
            averageGradient(other.averageGradient),
            entropy(other.entropy),
      mask(std::move(other.mask)) {
    other.footprint = nullptr;
}

ImageMetadata& ImageMetadata::operator=(ImageMetadata&& other) noexcept {
    if (this != &other) {
        if (footprint) ::OGRGeometryFactory::destroyGeometry(footprint);
        
        filePath = std::move(other.filePath);
        fileName = std::move(other.fileName);
        dateStr = std::move(other.dateStr);
        nativeProjWKT = std::move(other.nativeProjWKT);
        footprint = other.footprint;
        score = other.score;
        cloudPercent = other.cloudPercent;
        averageGradient = other.averageGradient;
        entropy = other.entropy;
        mask = std::move(other.mask);
        
        other.footprint = nullptr;
    }
    return *this;
}

}
}
}