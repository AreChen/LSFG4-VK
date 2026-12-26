# LSFG4-VK

独立开发的 LSFG 4.0 Vulkan 运行库。宿主传入 RGBA8 图像，在自己的 Vulkan 命令缓冲中记录 2×、3× 或 4× 插帧任务。解码、输入帧率识别、送显节奏和窗口管理由宿主负责。

[English](README.md) · [接入说明](docs/integration.md) · [测试方法与结果](docs/testing.md) · [第三方许可](NOTICE.md)

[![自制跑步测试场景第 34 帧，从左到右依次为参考真帧、安卓 3.1 保护版和安卓 4.0](docs/runlab.webp)](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)

**[下载 60 秒对比影片](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)** · 1080p60 · 约 42 MB · [时间轴与实测数据](https://github.com/AreChen/XStreaming/blob/e236dc357c818bbee250ed02d86eebfad118098d/pr363/README.md)

上图选自我们制作的 Run Lab 测试场景。相同的两帧输入，观察帽子和身后车道线。这个特例便于观察差异，平均结果与仍有退步的场景见[测试说明](docs/testing.md)。

## 在 XStreaming 里使用

直接使用播放器的用户可以看[桌面版指南](https://github.com/AreChen/XStreamingDesktop/blob/5f504dee8e491bcd2fe239f0782b1e5b64050e8f/wiki/lsfg/README.zh_CN.md)或[安卓版指南](https://github.com/Geocld/XStreaming/blob/main/docs/lsfg4-android.md)。只有接入其他应用或运行独立示例时才需要编译本库。

**4.0 文件在哪？** 在 Steam 将自己购买的 [Lossless Scaling](https://store.steampowered.com/app/993090/) 更新到最新默认分支。右键 **Lossless Scaling → 管理 → 浏览本地文件**，选择 **`Lossless.dll`**。如果之前切换过 `lsfg-vk` 分支，请先切回默认分支。单独的 `lsfg-vk.dll` 用于 3.1。

**[观看 Windows 和 Linux 掌机 Xbox 实机演示](https://raw.githubusercontent.com/AreChen/XStreamingDesktop/2b7c806b39b034b38be30db711db2accda34290b/XStreaming-LSFG4.mp4)** · 32 秒 · 1080p60 · [读数、截图与时间记录](https://github.com/AreChen/XStreamingDesktop/tree/2b7c806b39b034b38be30db711db2accda34290b)

| 接入平台 | 客户端实测 |
| --- | --- |
| [Windows x64](https://github.com/Geocld/XStreamingDesktop/pull/83) | RTX 3080 Ti，1440p，3× 插帧后输出 90.00 FPS（含原帧）。受本次显示同步节奏限制，客户端平均绘制 59.89 FPS。 |
| [Linux 掌机](https://github.com/Geocld/XStreamingDesktop/pull/83) | ROG Ally Z1 Extreme，Bazzite，VA-API 与 DMA-BUF 直连。1080p HQ、3× 输出 89.73 FPS，X11 每秒记录到约 88.63 个不同的呈现时点。 |
| [Android](https://github.com/Geocld/XStreaming/pull/363) | 原生串流使用 Vulkan。[设备测试](docs/testing.md)覆盖 Vulkan 1.1 扩展路径、混合精度和预处理选项。 |

以上是客户端短时实测。两端分辨率和测量方法不同，不能据此比较 GPU 性能。应用负责输入采样、断帧处理和送显，详见[桌面接入说明](docs/integration.md#desktop-playback)。

## 支持范围

- 运行库负责多尺度计算图、资源绑定、历史特征管理和双组输出。每对输入只做一轮运动估计，不同时间点复用结果。
- 模型与计算程序来自使用者自己购买的 Lossless Scaling。[校验 4.0 使用的 32 个计算程序](docs/integration.md#model-compatibility)。Steam 更新文件中的无关内容时，仍可识别相同模型。库只读取数据并在内存中转换，仓库不提供模型文件或提取出的着色器。
- 已在 OnePlus 8（Adreno 650、Vulkan 1.1）、Adreno 840 平板与 Windows RTX 3080 Ti 上回放验证。支持 Vulkan 1.2+ 和具备所需扩展的 Vulkan 1.1 设备，详见[接入说明](docs/integration.md)。
- 本仓库提供 C++ 库和命令行示例。XStreaming 桌面版的 Vulkan 4.0 接入要求 Vulkan 1.2 及以上，独立库在满足扩展要求时还支持 Vulkan 1.1。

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

最后四个参数依次为**宽度、高度、倍率、光流百分比**。示例有 9 张输入帧，4× 会写出 24 张中间帧。只想在 CPU 上检查文件时，运行 `build/ff4-tests "/path/to/Lossless.dll"`。Windows 多配置构建使用 `build/Release/ff4-tests.exe`。检查失败时先核对 Steam 分支和文件名。如果模型内容有变，需要重新验证兼容性。

## 可选功能

回放命令的光流百分比后可追加以下参数。

- `--mixed-fp16` 仅将部分权重点积改为半精度。默认使用 FP32。混合精度需要 Vulkan 1.2 及以上和 `shaderFloat16` 支持。
- `--paired-flow` 为正反向光流分配独立的临时空间，把互不依赖的计算放在同一批执行。会多占用一些显存，减少同步等待。
- `--mixed-features` 将半精度点积扩展到特征提取，须同时指定 `--mixed-fp16`。部分像素可能有变化，部分显卡上也可能更慢。
- `--profile` 在 CSV 中增加预处理与特征提取、运动估计、合成三个阶段的 GPU 耗时。可用 `--gpu=N` 按 Vulkan 枚举顺序指定显卡，序号从 0 开始。
- `--pyramid=auto|original|tiled` 选择首轮预处理路径。默认自动测速。本次实测 Adreno 650 选择分块，Adreno 840 保留原始路径。分块不会降低光流分辨率。
- `--guard` 启用实验性的静态边缘保护。默认关闭。本次跑步场景中画质收益很小。

**桌面端建议先固定精度和光流比例，单独测试 `--paired-flow`。** 在 RTX 3080 Ti 的 [Windows 工作进程对照测试](docs/testing.md#windows-flow-scheduling)中，1440p 插帧计算耗时中位数降低了 12.7%～14.5%。计入复制和跨进程通信后，整次请求耗时中位数降低了 1.4%～4.1%。再启用 `--mixed-features` 会让这张卡的计算变慢。两项优化默认都关闭。

分块与边缘保护需要构建时使用 `glslc`。Android 默认编译这两个功能，桌面端可在 CMake 配置时加 `-DFF4_BUILD_AUX_SHADERS=ON`。详见[接口用法](docs/integration.md#runtime-options)和[实测数据](docs/testing.md#mixed-precision-and-edge-protection)。

自主开发的运行库采用 [GPL-3.0-only](LICENSE)。第三方组件保留原许可，详见[来源和许可说明](NOTICE.md)。此项目与 Lossless Scaling 官方无隶属关系。
