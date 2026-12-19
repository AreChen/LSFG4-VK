# LSFG4-VK

**An independent Vulkan 1.2 runtime for LSFG 4.0.** Record 2×, 3× or 4× frame interpolation into a compute command buffer on your own device. The runtime accepts RGBA8 images and leaves decoding, presentation and pacing to the host.

[简体中文](README.zh-CN.md) · [Integration](docs/integration.md) · [Validation](docs/testing.md) · [Third-party notices](NOTICE.md)

[![Run Lab, frame 34. The reference, the Android 3.1 guard and the 4.0 runtime on an identical input pair](docs/runlab.webp)](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)

**[Download the 60-second comparison](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)** · 1080p60 · 42 MB · [Chapter guide and measurements](https://github.com/AreChen/XStreaming/blob/e236dc357c818bbee250ed02d86eebfad118098d/pr363/README.md)

*Our Run Lab test scene. Look at the cap and road markings behind the runner. This is one deliberately difficult frame. See [the full test conditions](docs/testing.md) for the averages and cases that got worse.*

## What you need

- CMake 3.22+, a C++20 compiler and the Vulkan SDK, or an Android NDK toolchain.
- A Vulkan 1.2 device with the [required features](docs/integration.md). The replay tool skips software devices.
- Your own licensed copy of **Lossless.dll** from Steam build **27515791** of Lossless Scaling for GPU inference. The exact file is validated before the runtime reads its resources. No DLL is needed to build or run CTest.

The runtime implements the GPU resource graph, descriptor mapping, feature history, shared motion estimation across output phases and alternating sets of output images. The LSFG model and compute programs come from the user-supplied file. The library reads it as data and translates selected compute resources in memory. It never loads the DLL as executable code.

## Build

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

For Android arm64, use the NDK toolchain. The example was tested with NDK 27.0.12077973.

~~~sh
cmake -S . -B build-android -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DCMAKE_BUILD_TYPE=Release
cmake --build build-android --parallel
~~~

## Try an interpolation

The sample takes two or more tightly packed RGBA8 frames. It writes only the generated frames in timestamp order. Give it a new output path on each run. Below, each input interval produces three intermediate images. With a multi-configuration generator on Windows use `build/Release/ff4-replay.exe`.

~~~sh
python tests/motion.py make source.rgba
build/ff4-replay "/path/to/Lossless.dll" source.rgba mid.rgba 512 320 4 100
python tests/motion.py check mid.rgba 4
~~~

[Porting guide](docs/integration.md) · [Runnable example](examples/replay.cpp) · [Public API](include/ff4/session.hpp)

## Status

Verified on an Adreno 840 tablet and a GeForce RTX 3080 Ti. The Android client preview is separate from the 3.1 changes in [XStreaming #363](https://github.com/Geocld/XStreaming/pull/363). This repository ships a library and a replay tool. It contains no player APK, model, DLL, shader dump or captured game footage.

The original runtime is available under [GNU GPL v3.0 only](LICENSE). Dependencies retain their own notices and licenses. This independent project has no affiliation with Lossless Scaling. See [NOTICE.md](NOTICE.md).