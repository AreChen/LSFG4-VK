# LSFG4-VK

**An independent Vulkan runtime for LSFG 4.0.** Record 2×, 3× or 4× frame interpolation into a compute command buffer on your own device. The runtime accepts RGBA8 images and leaves decoding, presentation and pacing to the host.

[简体中文](README.zh-CN.md) · [Integration](docs/integration.md) · [Validation](docs/testing.md) · [Third-party notices](NOTICE.md)

[![Run Lab, frame 34. The reference, the Android 3.1 guard and the 4.0 runtime on an identical input pair](docs/runlab.webp)](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)

**[Download the 60-second comparison](https://raw.githubusercontent.com/AreChen/XStreaming/e236dc357c818bbee250ed02d86eebfad118098d/pr363/xstreaming-363.mp4)** · 1080p60 · 42 MB · [Chapter guide and measurements](https://github.com/AreChen/XStreaming/blob/e236dc357c818bbee250ed02d86eebfad118098d/pr363/README.md)

*Our Run Lab test scene. Look at the cap and road markings behind the runner. This is one deliberately difficult frame. See [the full test conditions](docs/testing.md) for the averages and cases that got worse.*

## Using XStreaming?

For player setup, follow the [desktop guide](https://github.com/AreChen/XStreamingDesktop/blob/5f504dee8e491bcd2fe239f0782b1e5b64050e8f/wiki/lsfg/README.md) or [Android guide](https://github.com/Geocld/XStreaming/blob/main/docs/lsfg4-android.md). You only need to build this library if you are integrating it or running the standalone sample.

**Find the model** in your own copy of [Lossless Scaling](https://store.steampowered.com/app/993090/). In Steam, select the latest default branch, wait for the update, then right-click **Lossless Scaling → Manage → Browse local files**. Choose **`Lossless.dll`**. If you previously chose the `lsfg-vk` branch, switch back to the default first. The separate `lsfg-vk.dll` file is for 3.1.

**[Watch the Windows and Linux Xbox demo](https://raw.githubusercontent.com/AreChen/XStreamingDesktop/2b7c806b39b034b38be30db711db2accda34290b/XStreaming-LSFG4.mp4)** · 32 s · 1080p60 · [HUD samples and traces](https://github.com/AreChen/XStreamingDesktop/tree/2b7c806b39b034b38be30db711db2accda34290b)

| Integration | What runs on the client |
| --- | --- |
| [Windows x64](https://github.com/Geocld/XStreamingDesktop/pull/83) | RTX 3080 Ti, 1440p. At 3× the client produced 90.00 FPS including originals and drew 59.89 FPS at the observed display cadence. |
| [Linux handheld](https://github.com/Geocld/XStreamingDesktop/pull/83) | ROG Ally Z1 Extreme, Bazzite, VA-API and DMA-BUF. At 1080p HQ and 3× the client produced 89.73 FPS. X11 recorded 88.63 distinct presentation ticks/s. |
| [Android](https://github.com/Geocld/XStreaming/pull/363) | Native streaming with Vulkan. The [device tests](docs/testing.md) cover Vulkan 1.1 with extensions, mixed precision and preprocessing options. |

These are short client runs. The two desktop clients used different resolutions and measurement methods. The library records GPU work. The host selects the input cadence, handles gaps and schedules presentation. See [desktop integration notes](docs/integration.md#desktop-playback).

## What you need

- CMake 3.22+, a C++20 compiler and the Vulkan SDK, or an Android NDK toolchain.
- Vulkan 1.2+ or Vulkan 1.1 with the [required features](docs/integration.md). The replay tool skips software devices.
- Your own 4.0 `Lossless.dll` for interpolation. Building and running CTest need no DLL. The library [validates the 32 required compute programs](docs/integration.md#model-compatibility), so unrelated Steam packaging updates can work without changing this library.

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

The last four numbers are **width, height, multiplier and flow percentage**. A 4× replay of nine input frames writes 24 intermediate frames. To check a local DLL without using the GPU, run `build/ff4-tests "/path/to/Lossless.dll"` (on Windows, `build/Release/ff4-tests.exe`). If the check fails, confirm the Steam branch and filename. A changed model requires a compatibility review.

Optional replay flags go after the flow percentage.

- `--mixed-fp16` uses half precision for selected weight dot products. This requires Vulkan 1.2+ and `shaderFloat16`. Baseline FP32 remains the default.
- `--paired-flow` gives forward and backward flow separate workspace and batches independent passes. It trades some GPU memory for fewer barriers.
- `--mixed-features` extends `--mixed-fp16` to feature extraction. Pass both flags. This can change individual pixels and may cost time on some GPUs.
- `--profile` adds GPU timings for preparation, motion estimation and synthesis to the CSV. Use `--gpu=N` to select a physical device by its zero-based Vulkan enumeration index.
- `--pyramid=auto|original|tiled` selects the first preprocessing pass. The default is auto. The [GPU probe](docs/testing.md#android-pyramid-performance) chose tiled on Adreno 650 and original on Adreno 840.
- `--guard` enables experimental correction of stationary edges. It defaults to off. The measured quality improvement was negligible in our running scene.

**Desktop tuning.** Try `--paired-flow` first, keeping precision and flow scale fixed. In a [Windows worker test](docs/testing.md#windows-flow-scheduling) on one RTX 3080 Ti, median interpolation time fell 12.7–14.5% at 1440p. Including copies and IPC, median request time fell 1.4–4.1%. Adding `--mixed-features` made GPU computation slower on this card. Both options default to off.

Tiled preprocessing and guard need `glslc` at build time. Android enables these passes by default. On desktop, configure with `-DFF4_BUILD_AUX_SHADERS=ON` to include them. See [device requirements](docs/integration.md#runtime-options) and [measurements](docs/testing.md#mixed-precision-and-edge-protection).

[Porting guide](docs/integration.md) · [Runnable example](examples/replay.cpp) · [Public API](include/ff4/session.hpp)

## Status

This repository ships a library and a replay tool. It contains no player APK, model, DLL, shader dump or captured game footage.

The original runtime is available under [GNU GPL v3.0 only](LICENSE). Dependencies retain their own notices and licenses. This independent project has no affiliation with Lossless Scaling. See [NOTICE.md](NOTICE.md).
