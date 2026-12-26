# Embedding the runtime

Link the static target from an existing CMake project.

~~~cmake
add_subdirectory(vendor/LSFG4-VK)
target_link_libraries(your_player PRIVATE LSFG4::Vulkan)
~~~

## Device requirements

Request Vulkan 1.2 when available. Vulkan 1.1 devices must expose all three names in `ff4::extensions11`. Enable these extensions at device creation and chain `VkPhysicalDeviceVulkanMemoryModelFeatures` with vulkanMemoryModel set to true. The compiler targets SPIR-V 1.4 with SPV_KHR_vulkan_memory_model for Vulkan 1.1 physical devices and SPIR-V 1.5 for newer devices. Call `ff4::supports(physical)` for an initial feature check. The host must **enable** robustBufferAccess, shaderStorageImageExtendedFormats, shaderStorageImageWriteWithoutFormat and vulkanMemoryModel when creating the device. Use a compute queue. The replay example shows these steps. The runtime also checks optimal tiling, storage descriptors and dispatch limits during initialization. Some devices advertising Vulkan 1.2 may still fail initialization. Keep normal playback available if this happens.

## Model compatibility

Read the user's Steam `Lossless.dll` into memory as data. Limit reads to `ff4::maxFileBytes` (64 MiB) before allocating. The [replay loader](../examples/replay.cpp) shows one way to do this. Run `ff4::accepts(bytes)` before replacing a working import. It runs on the CPU, returns false for malformed or unsupported files and says nothing about GPU capabilities. Pass the same bytes to `Session`, which checks them again before translating the shaders. Keep the previous file or normal playback available if initialization fails.

The [resource reader](../src/model.hpp) checks the PE32+ resource table, then the 32 DXBC programs at RT_RCDATA IDs 401–432, language 1033. It hashes the little-endian 32-bit length and payload of each program in ascending ID order. The digest covers the required programs only. The loader never executes DLL code. File timestamps, unrelated resources and trailing metadata can change. A different model payload, a missing ID or an incompatible layout still fails validation. Do not use this result to establish the authenticity of an executable or to load the DLL with the system loader.

## Images and sequencing

- Allocate single-layer, single-mip, single-sample VK_FORMAT_R8G8B8A8_UNORM images at the configured resolution. Use SAMPLED for input and STORAGE for output, with any additional transfer or sampling flags required by the host.
- Keep all external images alive and in GENERAL layout during dispatch. Handle queue ownership transfers, input visibility, and output visibility to subsequent readers yourself. Wait for consumers before reusing output images. One session owns one ordered history. Never execute two dispatch sequences for that history concurrently.
- Pass one input image and optionally a second input slot. The boolean in record selects the input slot independently from the history bank. A single output set contains multiplier minus one distinct images. For alternating output sets, pass twice that count, first bank 0 then bank 1.
- Submit a seed on the first frame, then toggle the history bank once per accepted input. Use advance to consume an input without producing an interpolated image across a gap. Reseed on a seek or a scene discontinuity. The session does not inspect frame timestamps. When replaying, show the generated images between their corresponding originals.

~~~cpp
#include <ff4/session.hpp>

// The caller owns all Vulkan objects shown here.
ff4::Config config{{2560, 1440}, 0.85f, 3};
ff4::Images slots{input0, input1, {a0, a1, b0, b1}};
ff4::Session session({physical, device}, config, slots, licensedBytes);

// Record each call into its corresponding command buffer.
// The host submits these in order and provides external image barriers.
session.record(cmd0, 0, ff4::Step::seed);
auto first = session.record(cmd1, 1, ff4::Step::interpolate, true);
// first.first == 2 and first.count == 2. Display b0 then b1.
auto next = session.record(cmd2, 0, ff4::Step::interpolate);
// next.first == 0 and next.count == 2. Display a0 then a1.
~~~

For each valid pair the final synthesis runs once per intermediate time. At 2× the time is 1/2. At 3× the times are 1/3 and 2/3. At 4× they are 1/4, 1/2 and 3/4. Flow scale changes the intermediate resolution. The output resolution stays fixed.

If the host can present just one intermediate, request `ff4::Step::midpoint` for that pair.
It runs the existing 2× synthesis at 1/2, advances history once and leaves the configured
multiplier intact. Use the returned range. A dual-bank 4× session writes slot 0 or 3
for this step, even though a full 4× pass puts its midpoint in slot 1 or 4.
Other slots may contain stale results. A 3× host must explicitly time the single frame at 1/2
if it uses this option. If no presentation slot is available, use `Step::advance`.

Wait for all recorded work to finish before destroying a session, the device or the images. Recreate the session on a size, scale or multiplier change. A second set of three 1440p output images adds about 42 MiB at 4×. The session's allocatedBytes reports internal allocations only.

The [sample](../examples/replay.cpp) deliberately uses a blocking queue wait and host staging for reproducibility. A real player should drive submission and display with fences or semaphores and an explicit presentation budget.

## Desktop playback

The [XStreamingDesktop integration](https://github.com/Geocld/XStreamingDesktop/pull/83) illustrates two host strategies. That PR pins an earlier core and applies the resource check locally. This revision includes the 4.0 check in the library.

- **Windows** can compute all phases and read back only those the display can use. At 30 FPS input, 4× and 60 Hz, the host can choose the midpoint and the next original. Carry fractional timing between callbacks to avoid accumulating drift. Track total output and draws separately.
- **Linux** can import decoded surfaces, convert NV12 to RGBA8 on the GPU, then feed the images to the session. A second output bank lets the host present one set while later work uses the other. With separate queue families, transfer ownership and synchronize both directions before reusing a bank. Keep history updates ordered on the compute queue. Mailbox and FIFO selection belongs to the host swapchain.
- **Both** should preserve a path for original frames if the device or model check fails. Use the stream timestamps for any gap decisions. A discontinuity may require a fresh seed even when the network continues sending frames.

The library itself does not depend on VA-API, DMA-BUF, Electron, a swapchain or a window system.

## Runtime options

The defaults preserve the original schedule and FP32 weight computation, with edge protection off. Rebuild callers against the new `ff4::Device` layout. Configure the options before constructing a session.

~~~cpp
ff4::Device runtime{physical, device};
runtime.probeQueue = queue;
runtime.probeFamily = family;
runtime.pyramidMode = ff4::PyramidMode::automatic;
runtime.mixedWeightDots = enabledShaderFloat16 && ff4::supportsMixedPrecision(physical);
runtime.edgeGuard = false;
runtime.pairedFlow = true;     // Opt in to batching for this session.
runtime.mixedFeatures = false; // Keep the existing precision for feature extraction.
ff4::Session session(runtime, config, slots, licensedBytes);
~~~

### Flow scheduling

`pairedFlow` gives the two flow directions separate scratch images. At initialization the runtime groups passes that can run together based on the images bound for reading and writing. The host still submits one ordered stream of work per session. The option works independently of mixed precision.

Compare `Session::allocatedBytes()` and `Session::barrierCount()` at the same resolution and flow scale. The latter counts compute barriers before synthesis for an interpolated pair. Reset, synthesis and edge protection are excluded. The [Windows test](testing.md#windows-flow-scheduling) shows why a player should also measure the time spent copying frames.

### Precision

Use `ff4::supportsMixedPrecision(physical)` alongside `ff4::supports(physical)` during device selection. The precision check queries Vulkan 1.2+ and physical `shaderFloat16` support. Set `enabledShaderFloat16` only if your host also enabled that feature on the logical device. The replay example chains `VkPhysicalDeviceShaderFloat16Int8Features` at device creation. The explicit FP16 request fails on Vulkan 1.1. Keep it disabled there.

Only selected four-component dot products with literal weights use FP16. The runtime converts their results back to FP32. Coordinates and downstream accumulation retain their original precision. The model on disk is unchanged.

Set `mixedFeatures` to extend this optimization to feature extraction. Session construction rejects `mixedFeatures = true` without `mixedWeightDots = true`. Test this separately from scheduling because it can affect both pixel values and performance.

### GPU timestamps

Omit the final argument to `record` for normal playback. To profile a frame, use a queue family with nonzero `timestampValidBits` and allocate four consecutive queries in a `VK_QUERY_TYPE_TIMESTAMP` pool. The host owns the pool and resets the range before recording.

~~~cpp
vkCmdResetQueryPool(cmd, pool, firstQuery, 4);
auto range = session.record(cmd, bank, ff4::Step::interpolate, alternate,
                            ff4::Timestamps{pool, firstQuery});
~~~

The four timestamps bracket preparation, motion estimation and synthesis in that order. The last stage includes edge protection if enabled. For `seed` and `advance`, read **only the first two** queries. Wait for the submission to finish before reading results or reusing slots. Compute adjacent tick differences modulo the queue's valid timestamp bits and multiply by `timestampPeriod` to obtain nanoseconds. The [replay example](../examples/replay.cpp) reports milliseconds with `--profile`.

### Preprocessing and edge protection

The CMake option `FF4_BUILD_AUX_SHADERS` defaults to on for Android and off elsewhere. It requires `glslc` to compile the two independent GLSL passes. Set `FF4_GLSLC` to the compiler path if needed. A build without these passes supports original preprocessing and rejects forced tiled mode or edge protection.

- `PyramidMode::automatic` uses the original when available unless a probe favors the tiled path. Provide a matching compute queue and family to run the synchronous probe. Serialize access to that queue during session construction. Without a queue, the smaller workgroup is chosen only if the original exceeds device limits and tiled fits. Read `Session::usesTiledPyramid()` to confirm the choice.
- `PyramidMode::original` and `PyramidMode::tiled` skip timing. Use these overrides to compare both paths at the same resolution.
- `edgeGuard` adds one in-place pass per generated image. Each invocation checks agreement between the two source frames and neighboring samples. It only reads its own generated pixel. Use an RGBA8 storage image supporting reads and writes. This pass does not reconstruct newly revealed background.

See [GPU timings](testing.md#android-pyramid-performance) and [precision and edge tests](testing.md#mixed-precision-and-edge-protection).
