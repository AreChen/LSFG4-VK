// SPDX-License-Identifier: GPL-3.0-only
#include <ff4/session.hpp>
#include "vk4.hpp"

namespace ff4 {
bool supports(VkPhysicalDevice p) {
    if (!p)
        return false;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(p, &props);
    if (props.apiVersion < VK_API_VERSION_1_2)
        return false;
    VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v12};
    vkGetPhysicalDeviceFeatures2(p, &query);
    return v12.vulkanMemoryModel && query.features.robustBufferAccess &&
           query.features.shaderStorageImageExtendedFormats &&
           query.features.shaderStorageImageWriteWithoutFormat;
}
bool accepts(const std::vector<uint8_t>& file) { return fg4::Module::matches(file); }
struct Session::State {
    const uint32_t multiplier;
    const bool dual, alternate;
    fg4::Executor engine;
    State(Device d, Config c, const Images& images, const std::vector<uint8_t>& file)
        : multiplier(c.multiplier), dual(images.outputs.size() == 2 * (multiplier - 1)),
          alternate(images.alternate != VK_NULL_HANDLE),
          engine(d, {int(c.extent.width), int(c.extent.height)}, c.flowScale, true) {
        engine.init(file, images.input, images.outputs, 0, images.alternate, dual);
    }
};
Session::Session(Device d, Config c, const Images& images, const std::vector<uint8_t>& file) {
    if (c.multiplier < 2 || c.multiplier > 4 || c.extent.width > 4096 || c.extent.height > 4096 ||
        (images.outputs.size() != c.multiplier - 1 && images.outputs.size() != 2 * (c.multiplier - 1)))
        throw std::invalid_argument("Invalid image dimensions, multiplier or output count");
    if (!d.device || !d.physical || !images.input || images.input == images.alternate)
        throw std::invalid_argument("Missing device or invalid input images");
    for (size_t i = 0; i < images.outputs.size(); ++i) {
        auto image = images.outputs[i];
        if (!image || image == images.input || image == images.alternate ||
            std::find(images.outputs.begin(), images.outputs.begin() + i, image) !=
                images.outputs.begin() + i)
            throw std::invalid_argument("Missing or aliased output");
    }
    if (!supports(d.physical))
        throw std::runtime_error("Required Vulkan 1.2 features unavailable");
    state = std::make_unique<State>(d, c, images, file);
}
Session::~Session() = default;
VkDeviceSize Session::allocatedBytes() const { return state->engine.allocated; }
Session::Range Session::record(VkCommandBuffer cmd, uint32_t bank, Step step, bool alt) const {
    if (!cmd || bank > 1 || (alt && !state->alternate))
        throw std::invalid_argument("Invalid command buffer, bank or input slot");
    const unsigned n = step == Step::interpolate ? state->multiplier - 1 : 0;
    state->engine.run(cmd, int(bank), step == Step::seed, n + 1, alt);
    return {state->dual && n ? bank * n : 0, n};
}
} // namespace ff4