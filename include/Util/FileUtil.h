#pragma once
#include <string>
#include <filesystem>
#include <system_error>

namespace RSPIP {
namespace Util {

class FileUtil {
public:
    /**
     * 获取一个可写的路径。
     * 1. 尝试删除已存在文件（若未被占用则覆盖）。
     * 2. 若删除失败（被占用），则自动生成 _1, _2 等后缀名。
     */
    static std::string GetSafeOutputPath(const std::string& desiredPath) {
        namespace fs = std::filesystem;
        fs::path p(desiredPath);
        
        // 如果父目录不存在，先创建目录
        if (!p.parent_path().empty() && !fs::exists(p.parent_path())) {
            fs::create_directories(p.parent_path());
        }

        // 尝试直接物理覆盖（删除旧文件）
        if (fs::exists(p)) {
            std::error_code ec;
            if (fs::remove(p, ec)) {
                return desiredPath; // 删除成功，直接使用原路径
            }
        }

        // 如果走到这里，说明文件被占用或删除失败，启动自动编号逻辑
        std::string parentDir = p.parent_path().string();
        std::string stem = p.stem().string();
        std::string ext = p.extension().string();

        int counter = 1;
        std::string finalPath = desiredPath;
        while (fs::exists(finalPath)) {
            fs::path newPath = fs::path(parentDir) / (stem + "_" + std::to_string(counter) + ext);
            finalPath = newPath.string();
            counter++;
        }
        return finalPath;
    }
};

}
}