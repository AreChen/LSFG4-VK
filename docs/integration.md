# Embedding the runtime

Link the static target from an existing CMake project.

~~~cmake
add_subdirectory(vendor/LSFG4-VK)
target_link_libraries(your_player PRIVATE LSFG4::Vulkan)
~~~

## Device requirements

Request Vulkan 1.2 when available. Vulkan 1.1 devices must expose all three names in `ff4::extensions11`. Enable these extensions at device creation and chain `VkPhysicalDeviceVulkanMemoryModelFeatures` with vulkanMemoryModel set to true. The compiler targets SPIR-V 1.4 with SPV_KHR_vulkan_memory_model for Vulkan 1.1 physical devices and SPIR-V 1.5 for newer devices. Call `ff4::supports(physical)` for an initial feature check. The host must **enable** robustBufferAccess, shaderStorageImageExtendedFormats, shaderStorageImageWriteWithoutFormat and vulkanMemoryModel when creating the device. Use a compute queue. The replay example shows these steps. The runtime also checks optimal tiling, storage descriptors and dispatch limits during initialization. Some devices advertising Vulkan 1.2 may still fail initialization. Keep normal playback available if this happens.

The one supported owner-supplied file is Lossless.dll from Steam build 27515791 (6,267,904 bytes). Its SHA-256 is `91bf76c28891de37b93ebf34c21b4f195da518a0a6f69e9f5dd642e04bb0d540`. A change of build may change resource IDs and layouts. The session rejects an unknown file before decoding resources.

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

Wait for all recorded work to finish before destroying a session, the device or the images. Recreate the session on a size, scale or multiplier change. A second set of three 1440p output images adds about 42 MiB at 4×. The session's allocatedBytes reports internal allocations only.

The [sample](../examples/replay.cpp) deliberately uses a blocking queue wait and host staging for reproducibility. A real player should drive submission and display with fences or semaphores and an explicit presentation budget.

### Optional Android probe

The Android build requires the NDK shader tools. Set Device.probeQueue and Device.probeFamily to a matching compute queue and its family and serialize access to that queue during Session construction to allow automatic first-pass tuning. Otherwise no probe is submitted. Session::usesTiledPyramid reports the selected implementation. See [measurements](testing.md#android-pyramid-performance).
