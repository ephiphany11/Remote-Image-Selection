# MOSAIC 统一接口说明

## 1. 接口目标
对现有流程进行统一封装，提供稳定的请求/响应模型，便于外部系统调用和老师评审。

处理流程保持不变：
1. 元数据提取
2. 网格生成
3. UCS 选择
4. 镶嵌与匀色

## 2. 头文件接口
接口定义位于 `include/Algorithm/MosaicPipeline.h`。

### 2.1 状态码
- `MosaicStatus::Ok`：成功
- `MosaicStatus::InvalidArgument`：参数非法
- `MosaicStatus::InputNotFound`：输入路径不存在
- `MosaicStatus::NoCandidateImages`：无有效候选影像
- `MosaicStatus::GridGenerationFailed`：网格生成失败
- `MosaicStatus::MosaicBuildFailed`：镶嵌失败

### 2.2 请求结构 `MosaicRequest`
必填字段：
- `inputDir`
- `outputDir`
- `toiDate`
- `bounds.minX / bounds.maxX / bounds.minY / bounds.maxY`
- `referenceBaseMapPath`

可选字段：
- `gridSize`（默认 `0.05`）
- `outputMosaicFileName`（默认 `mosaic.tif`）
- `outputGridFileName`（默认 `grid_result.shp`）
- `projLibPath`
- `projDataPath`

### 2.3 响应结构 `MosaicResponse`
核心输出：
- `status`
- `message`
- `mosaicPath`
- `gridResultPath`
- `discoveredSafeCount`
- `validCandidateCount`
- `targetGridCount`
- `coveredGridCount`
- `usedImageCount`

### 2.4 调用入口
- 运行接口：`DefaultMosaicPipeline::Run(const MosaicRequest&)`
- JSON 加载：`LoadMosaicRequestFromJson(const std::string&, MosaicRequest&, std::string&)`

## 3. 启动方式
### 3.1 命令行参数模式
`SelectionStandalone <输入目录> <输出目录> <目标日期> <MinX> <MaxX> <MinY> <MaxY> <全省参考底图路径>`

### 3.2 JSON 配置模式
`SelectionStandalone --config <配置JSON路径>`

## 4. JSON 字段规范
示例见 `pipeline_config.example.json`。

字段名要求：
- 字符串：`inputDir`、`outputDir`、`toiDate`、`referenceBaseMapPath`
- 数值：`minX`、`maxX`、`minY`、`maxY`
- 可选：`gridSize`、`outputMosaicFileName`、`outputGridFileName`、`projLibPath`、`projDataPath`

## 5. 示例代码
```cpp
#include "Algorithm/MosaicPipeline.h"

RSPIP::Algorithm::MosaicRequest req;
req.inputDir = "E:/data/safe";
req.outputDir = "E:/data/out";
req.toiDate = "20260401";
req.bounds.minX = 118.0;
req.bounds.maxX = 123.0;
req.bounds.minY = 34.0;
req.bounds.maxY = 38.5;
req.referenceBaseMapPath = "E:/data/basemap.tif";

RSPIP::Algorithm::DefaultMosaicPipeline pipeline;
auto resp = pipeline.Run(req);
if (!resp.IsSuccess()) {
    // 错误处理
}
```
