// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <memory>
#include <vector>

namespace ff4 {
struct Device {
    VkPhysicalDevice physical;
    VkDevice device;
};
struct Config {
    VkExtent2D extent;
    float flowScale = 1.0f;
    uint32_t multiplier = 2;
};
struct Images {
    // Borrowed RGBA8 UNORM images, one mip, one layer, GENERAL during dispatch.
    VkImage input;
    VkImage alternate = VK_NULL_HANDLE;
    // One or two banks, each containing multiplier - 1 outputs in time order.
    std::vector<VkImage> outputs;
};
enum class Step { seed, advance, interpolate };

// Capability check for device selection. Enable the documented features at device creation.
bool supports(VkPhysicalDevice physical);
bool accepts(const std::vector<uint8_t>& file);
class Session {
  public:
    Session(Device device, Config config, const Images& images, const std::vector<uint8_t>& file);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Record into an open primary command buffer. Caller serializes submissions.
    // Start at bank 0 with seed. Toggle bank at each successive input.
    // Returns the index of the first output in Images::outputs and the number written.
    struct Range {
        uint32_t first, count;
    };
    Range record(VkCommandBuffer cmd, uint32_t bank, Step step, bool alternate = false) const;
    VkDeviceSize allocatedBytes() const;

  private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace ff4