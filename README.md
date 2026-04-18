# Remote-Sensing-Image-Optimization.
对于哨兵二号（以后可能用于OSE卫星）的卫星遥感影像的优选，设计到大范围制图，制图区域为山东省，旨在利用一段时间内的拍摄到的所有遥感影像进行优选，镶嵌和去云和匀色，最终制图

## 统一接口（新增）

项目已提供统一调用接口，核心定义见：

- [include/Algorithm/MosaicPipeline.h](include/Algorithm/MosaicPipeline.h)

详细接口文档见：

- [API_INTERFACE.md](API_INTERFACE.md)

### 核心结构

- `MosaicRequest`：输入请求
- `MosaicResponse`：输出结果
- `MosaicStatus`：状态码
- `DefaultMosaicPipeline::Run`：统一执行入口

## 运行方式

### 方式 1：命令行参数模式

```bash
SelectionStandalone <输入目录> <输出目录> <目标日期> <MinX> <MaxX> <MinY> <MaxY> <全省参考底图路径>
```

示例：

```bash
SelectionStandalone E:/RSPIP/input_safe E:/RSPIP/output 20260401 118.0 123.0 34.0 38.5 E:/RSPIP/basemap/shandong_ref.tif
```

### 方式 2：JSON 配置模式

```bash
SelectionStandalone --config <配置JSON路径>
```

示例：

```bash
SelectionStandalone --config pipeline_config.example.json
```

配置模板文件：

- [pipeline_config.example.json](pipeline_config.example.json)

## 代码调用示例

```cpp
#include "Algorithm/MosaicPipeline.h"

RSPIP::Algorithm::MosaicRequest req;
req.inputDir = "E:/RSPIP/input_safe";
req.outputDir = "E:/RSPIP/output";
req.toiDate = "20260401";
req.bounds.minX = 118.0;
req.bounds.maxX = 123.0;
req.bounds.minY = 34.0;
req.bounds.maxY = 38.5;
req.referenceBaseMapPath = "E:/RSPIP/basemap/shandong_ref.tif";

RSPIP::Algorithm::DefaultMosaicPipeline pipeline;
RSPIP::Algorithm::MosaicResponse resp = pipeline.Run(req);

if (!resp.IsSuccess()) {
	// 处理失败
}
```

## 输出产物

- 镶嵌影像：`outputMosaicFileName`（默认 `mosaic.tif`，当前 main 里设置为 `haiyang.tif`）
- 网格结果：`outputGridFileName`（默认 `grid_result.shp`）
