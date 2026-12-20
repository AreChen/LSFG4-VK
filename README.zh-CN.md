# LSFG4-VK

独立开发的 LSFG 4.0 Vulkan 运行库。宿主传入 RGBA8 图像，在自己的 Vulkan 命令缓冲中记录 2×、3× 或 4× 插帧任务。解码、输入帧率识别、送显节奏和窗口管理由宿主负责。

[English](README.md) · [接入说明](docs/integration.md) · [测试方法与结果](docs/testing.md) · [第三方许可](NOTICE.md)

[![自制跑步测试场景第 34 帧，从左到右依次为参考真帧、安卓 3.1 保护版和安卓 4.0](docs/runlab.webp)](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)

**[下载 60 秒对比影片](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)** · 1080p60 · 约 42 MB · [时间轴与实测数据](https://github.com/AreChen/XStreaming/blob/e236dc357c818bbee250ed02d86eebfad118098d/pr363/README.md)

上图选自我们制作的 Run Lab 测试场景。相同的两帧输入，观察帽子和身后车道线。这个特例便于观察差异，平均结果与仍有退步的场景见[测试说明](docs/testing.md)。

## 支持范围

- 运行库负责多尺度计算图、资源绑定、历史特征管理和双组输出。每对输入只做一轮运动估计，不同时间点复用结果。
- 模型与计算程序来自使用者自己购买的 Lossless Scaling。仅适配 Steam 构建 27515791 的 Lossless.dll，按文件内容校验。库只读取数据并在内存中转换，仓库不提供模型文件或提取出的着色器。
- 已在 OnePlus 8（Adreno 650、Vulkan 1.1）、Adreno 840 平板与 Windows RTX 3080 Ti 上回放验证。支持 Vulkan 1.2+ 和具备所需扩展的 Vulkan 1.1 设备，详见[接入说明](docs/integration.md)。
- Android 4.0 客户端仍为技术预览。[XStreaming #363](https://github.com/Geocld/XStreaming/pull/363) 跟踪客户端接入进度。此仓库提供 C++ 库和命令行示例。

## 快速验证

需要 CMake 3.22 及以上、C++20、Vulkan SDK。Android ARM64 构建示例见[英文文档](README.md#build)。编译和普通测试不依赖 DLL。

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

有对应版本的正版文件后，可用以下命令生成测试图、插入三张中间帧并检查运动位置。Windows 多配置构建请使用 build/Release/ff4-replay.exe。输出只包含中间帧，路径必须尚未被占用。

~~~sh
python tests/motion.py make source.rgba
build/ff4-replay "/path/to/Lossless.dll" source.rgba mid.rgba 512 320 4 100
python tests/motion.py check mid.rgba 4
~~~

## 可选功能

回放命令的光流百分比后可追加以下参数。

- `--mixed-fp16` 仅将部分权重点积改为半精度。默认使用 FP32。混合精度需要 Vulkan 1.2 及以上和 `shaderFloat16` 支持。
- `--pyramid=auto|original|tiled` 选择首轮预处理路径。默认自动测速。本次实测 Adreno 650 选择分块，Adreno 840 保留原始路径。分块不会降低光流分辨率。
- `--guard` 启用实验性的静态边缘保护。默认关闭。本次跑步场景中画质收益很小。

分块与边缘保护需要构建时使用 `glslc`。Android 默认编译这两个功能，桌面端可在 CMake 配置时加 `-DFF4_BUILD_AUX_SHADERS=ON`。详见[接口用法](docs/integration.md#runtime-options)和[实测数据](docs/testing.md#mixed-precision-and-edge-protection)。

自主开发的运行库采用 [GPL-3.0-only](LICENSE)。第三方组件保留原许可，详见[来源和许可说明](NOTICE.md)。此项目与 Lossless Scaling 官方无隶属关系。
