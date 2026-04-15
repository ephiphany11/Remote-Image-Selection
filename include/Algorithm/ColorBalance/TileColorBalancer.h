#pragma once
#include <string>

namespace RSPIP::Algorithm::ColorBalance {

class TileColorBalancer {
public:
    /**
     * 瓦片级时空自适应匀色工作流
     * @param inputTileH1     输入的高分原始瓦片路径 (带有旧色彩和高频细节)
     * @param bigRefBaseMap   全省低分参考大底图路径 (提供目标正确色彩)
     * @param outputBalanced  输出的完美匀色瓦片路径
     * @return                处理是否成功
     */
    static bool ProcessTile(const std::string& inputTileH1, 
                            const std::string& bigRefBaseMap, 
                            const std::string& outputBalanced);
};

}