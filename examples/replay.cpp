// SPDX-License-Identifier: GPL-3.0-only
// Offline correctness example. It serializes the queue and includes staging in the timings.
#include <ff4/session.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {
void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (" + std::to_string(result) + ")");
}
uint32_t number(std::string_view s, uint32_t low, uint32_t high) {
    uint32_t n = 0;
    const auto end = s.data() + s.size();
    auto res = std::from_chars(s.data(), end, n);
    if (res.ec != std::errc{} || res.ptr != end || n < low || n > high)
        throw std::invalid_argument("Invalid numeric argument: " + std::string(s));
    return n;
}
std::vector<uint8_t> readModel(const char* path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    const std::streamoff length = f.tellg();
    if (length <= 0 || length > static_cast<std::streamoff>(ff4::maxFileBytes))
        throw std::runtime_error("Cannot read Lossless.dll or file exceeds 64 MiB");
    std::vector<uint8_t> bytes(static_cast<size_t>(length));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) || !ff4::accepts(bytes))
        throw std::runtime_error("Unsupported model. Use Lossless.dll from the default Steam branch of Lossless Scaling.");
    return bytes;
}

struct Gpu {
    VkInstance instance{};
    ff4::Device device{};
    uint32_t family{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    VkQueryPool timestamps{};
    uint64_t timestampMask{};
    double tickMs{};
    VkBuffer transfer{};
    VkDeviceMemory host{};
    void* pixels{};
    std::array<VkDeviceMemory, 8> backing{};
    std::array<VkImage, 8> image{};
    VkExtent2D size{};
    VkDeviceSize stride{};
    uint32_t outputsPerBank{};
    Gpu() = default;
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;
    ~Gpu() {
        auto d = device.device;
        if (d) {
            vkDeviceWaitIdle(d);
            vkDestroyCommandPool(d, pool, nullptr);
            vkDestroyQueryPool(d, timestamps, nullptr);
            if (pixels)
                vkUnmapMemory(d, host);
            vkDestroyBuffer(d, transfer, nullptr);
            vkFreeMemory(d, host, nullptr);
            for (size_t i = 0; i < image.size(); ++i) {
                vkDestroyImage(d, image[i], nullptr);
                vkFreeMemory(d, backing[i], nullptr);
            }
            vkDestroyDevice(d, nullptr);
        }
        vkDestroyInstance(instance, nullptr);
    }

    void open(bool mixed, bool profile, std::optional<uint32_t> requestedGpu) {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        uint32_t loader = 0;
        check(vkEnumerateInstanceVersion(&loader), "Vulkan loader");
        app.apiVersion = std::min(loader, uint32_t(VK_API_VERSION_1_2));
        app.pApplicationName = "LSFG4 replay";
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        check(vkCreateInstance(&ci, nullptr, &instance), "vkCreateInstance");
        uint32_t count = 0;
        check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "enumerate GPUs");
        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "enumerate GPUs");
        if (requestedGpu && *requestedGpu >= count)
            throw std::invalid_argument("GPU index out of range");
        bool missingTimestamps = false;
        for (uint32_t index = 0; index < count; ++index) {
            if (requestedGpu && index != *requestedGpu)
                continue;
            auto p = devices[index];
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(p, &props);
            if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU || !ff4::supports(p))
                continue;
            if (mixed && !ff4::supportsMixedPrecision(p))
                continue;
            uint32_t n = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(p, &n, nullptr);
            std::vector<VkQueueFamilyProperties> qs(n);
            vkGetPhysicalDeviceQueueFamilyProperties(p, &n, qs.data());
            for (uint32_t i = 0; i < n; ++i) {
                if (!(qs[i].queueFlags & VK_QUEUE_COMPUTE_BIT))
                    continue;
                const auto bits = qs[i].timestampValidBits;
                if (profile && (!bits || bits > 64 || !(props.limits.timestampPeriod > 0))) {
                    missingTimestamps = true;
                    continue;
                }
                float priority = 1.f;
                VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
                queueInfo.pQueuePriorities = &priority;
                queueInfo.queueFamilyIndex = i;
                queueInfo.queueCount = 1;
                VkPhysicalDeviceVulkanMemoryModelFeatures memory{
                    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES};
                memory.vulkanMemoryModel = VK_TRUE;
                VkPhysicalDeviceShaderFloat16Int8Features precision{
                    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES};
                if (mixed) {
                    precision.shaderFloat16 = VK_TRUE;
                    memory.pNext = &precision;
                }
                VkPhysicalDeviceFeatures f{};
                f.robustBufferAccess = f.shaderStorageImageExtendedFormats =
                    f.shaderStorageImageWriteWithoutFormat = VK_TRUE;
                VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &memory};
                if (props.apiVersion < VK_API_VERSION_1_2) {
                    dc.enabledExtensionCount = std::size(ff4::extensions11);
                    dc.ppEnabledExtensionNames = ff4::extensions11;
                }
                dc.pEnabledFeatures = &f;
                dc.queueCreateInfoCount = 1;
                dc.pQueueCreateInfos = &queueInfo;
                VkDevice d{};
                if (vkCreateDevice(p, &dc, nullptr, &d) != VK_SUCCESS)
                    continue;
                device = {p, d};
                device.mixedWeightDots = mixed;
                family = i;
                vkGetDeviceQueue(d, i, 0, &queue);
                device.probeQueue = queue;
                device.probeFamily = family;
                const auto& l = props.limits;
                if (profile) {
                    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
                    qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
                    qi.queryCount = 4;
                    check(vkCreateQueryPool(d, &qi, nullptr, &timestamps), "create timestamp pool");
                    timestampMask = UINT64_MAX >> (64 - bits);
                    tickMs = double(l.timestampPeriod) / 1e6;
                }
                std::cerr << "Compute lanes=" << l.maxComputeWorkGroupInvocations
                          << " size=" << l.maxComputeWorkGroupSize[0] << "x" << l.maxComputeWorkGroupSize[1]
                          << " shared=" << l.maxComputeSharedMemorySize << " timestampBits=" << bits
                          << " GPU index=" << index << "\n";
                std::cerr << "GPU: " << props.deviceName << " Vulkan " << VK_VERSION_MAJOR(props.apiVersion)
                          << "." << VK_VERSION_MINOR(props.apiVersion) << " SPIR-V 1."
                          << (props.apiVersion < VK_API_VERSION_1_2 ? 4 : 5) << "\n";
                return;
            }
        }
        if (missingTimestamps)
            throw std::runtime_error("--profile requires a compute queue with timestamp support");
        throw std::runtime_error(mixed ? "No supported GPU with Vulkan 1.2 and shaderFloat16"
                                       : "No supported hardware Vulkan compute queue");
    }
    void allocate(VkMemoryRequirements req, VkMemoryPropertyFlags flags, VkDeviceMemory& dst) {
        VkPhysicalDeviceMemoryProperties mem{};
        vkGetPhysicalDeviceMemoryProperties(device.physical, &mem);
        for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
            if (!(req.memoryTypeBits & (1u << i)) || (mem.memoryTypes[i].propertyFlags & flags) != flags)
                continue;
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = req.size;
            ai.memoryTypeIndex = i;
            check(vkAllocateMemory(device.device, &ai, nullptr, &dst), "allocate memory");
            return;
        }
        throw std::runtime_error("No compatible memory heap");
    }
    ff4::Images prepare(ff4::Config config) {
        size = config.extent;
        outputsPerBank = config.multiplier - 1;
        stride = VkDeviceSize(size.width) * size.height * 4;
        auto d = device.device;
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.queueFamilyIndex = family;
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        check(vkCreateCommandPool(d, &pi, nullptr, &pool), "create pool");
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool;
        ai.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(d, &ai, &cmd), "allocate commands");
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = stride * config.multiplier;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        check(vkCreateBuffer(d, &bi, nullptr, &transfer), "create staging buffer");
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(d, transfer, &req);
        allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, host);
        check(vkBindBufferMemory(d, transfer, host, 0), "bind staging buffer");
        check(vkMapMemory(d, host, 0, bi.size, 0, &pixels), "map staging buffer");
        const unsigned count = config.multiplier * 2;
        for (uint32_t i = 0; i < count; ++i) {
            VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            info.imageType = VK_IMAGE_TYPE_2D;
            info.format = VK_FORMAT_R8G8B8A8_UNORM;
            info.extent = {size.width, size.height, 1};
            info.arrayLayers = info.mipLevels = 1;
            info.samples = VK_SAMPLE_COUNT_1_BIT;
            info.usage = i < 2 ? (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
                               : (VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
            check(vkCreateImage(d, &info, nullptr, &image[i]), "create image");
            vkGetImageMemoryRequirements(d, image[i], &req);
            allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, backing[i]);
            check(vkBindImageMemory(d, image[i], backing[i], 0), "bind image");
        }
        return {image[0], image[1], {image.begin() + 2, image.begin() + count}};
    }
    void barrier(VkPipelineStageFlags from, VkAccessFlags written, VkPipelineStageFlags to,
                 VkAccessFlags needed) {
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        m.srcAccessMask = written;
        m.dstAccessMask = needed;
        vkCmdPipelineBarrier(cmd, from, to, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
    uint32_t compute(const ff4::Session& session, uint64_t frame, bool midpoint) {
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &begin), "begin");
        if (frame == 0) {
            for (auto tex : image) {
                if (!tex)
                    break;
                VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
                m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                m.newLayout = VK_IMAGE_LAYOUT_GENERAL;
                m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                m.image = tex;
                m.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                     VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                                     0, nullptr, 0, nullptr, 1, &m);
            }
        }
        const auto b = uint32_t(frame % 2);
        VkBufferImageCopy region{};
        region.imageExtent = {size.width, size.height, 1};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        vkCmdCopyBufferToImage(cmd, transfer, image[b], VK_IMAGE_LAYOUT_GENERAL, 1, &region);
        barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        if (timestamps)
            vkCmdResetQueryPool(cmd, timestamps, 0, 4);
        const auto step = !frame ? ff4::Step::seed : midpoint ? ff4::Step::midpoint : ff4::Step::interpolate;
        auto range = session.record(cmd, b, step, b != 0, ff4::Timestamps{timestamps, 0});
        const uint32_t expected = !frame ? 0 : midpoint ? 1 : outputsPerBank;
        if (range.count != expected || range.first != b * outputsPerBank)
            throw std::runtime_error("Unexpected output range at input " + std::to_string(frame));
        if (range.count) {
            barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
            for (uint32_t i = 0; i < range.count; ++i) {
                region.bufferOffset = (i + 1) * stride;
                vkCmdCopyImageToBuffer(cmd, image[range.first + 2 + i], VK_IMAGE_LAYOUT_GENERAL, transfer, 1,
                                       &region);
            }
            barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                    VK_ACCESS_HOST_READ_BIT);
        }
        check(vkEndCommandBuffer(cmd), "end");
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        check(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE), "submit");
        check(vkQueueWaitIdle(queue), "wait");
        return range.count;
    }
    std::array<double, 3> stageTimes(bool interpolated) const {
        // The queue is idle. A seed only writes the two preparation timestamps.
        const uint32_t count = interpolated ? 4 : 2;
        uint64_t ticks[4]{};
        check(vkGetQueryPoolResults(device.device, timestamps, 0, count, sizeof(ticks), ticks,
                                    sizeof(uint64_t), VK_QUERY_RESULT_64_BIT),
              "read timestamps");
        std::array<double, 3> ms{};
        for (uint32_t i = 1; i < count; ++i)
            ms[i - 1] = ((ticks[i] - ticks[i - 1]) & timestampMask) * tickMs;
        return ms;
    }
};
} // namespace

int main(int argc, char** argv) try {
    if (argc < 8) {
        std::cerr << "ff4-replay Lossless.dll input.rgba intermediate.rgba width height factor flow-percent"
                     " [--mixed-fp16 [--mixed-features]] [--paired-flow] [--guard]"
                     " [--pyramid=auto|original|tiled] [--profile] [--gpu=N] [--alternate-midpoint]\n";
        return 2;
    }
    ff4::Config config{{number(argv[4], 128, 4096), number(argv[5], 128, 4096)},
                       number(argv[7], 25, 100) / 100.f,
                       number(argv[6], 2, 4)};
    bool mixed = false, mixedFeatures = false, paired = false, guard = false, profile = false;
    bool alternateMidpoint = false;
    std::optional<uint32_t> requestedGpu;
    auto pyramid = ff4::PyramidMode::automatic;
    for (int i = 8; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--mixed-fp16")
            mixed = true;
        else if (arg == "--mixed-features")
            mixedFeatures = true;
        else if (arg == "--paired-flow")
            paired = true;
        else if (arg == "--alternate-midpoint")
            alternateMidpoint = true;
        else if (arg == "--profile")
            profile = true;
        else if (arg.starts_with("--gpu="))
            requestedGpu = number(arg.substr(6), 0, UINT32_MAX);
        else if (arg == "--guard")
            guard = true;
        else if (arg == "--pyramid=original")
            pyramid = ff4::PyramidMode::original;
        else if (arg == "--pyramid=tiled")
            pyramid = ff4::PyramidMode::tiled;
        else if (arg == "--pyramid=auto")
            pyramid = ff4::PyramidMode::automatic;
        else
            throw std::invalid_argument("Unknown replay option: " + std::string(arg));
    }
    if (mixedFeatures && !mixed)
        throw std::invalid_argument("--mixed-features requires --mixed-fp16");
    auto bytes = readModel(argv[1]);
    std::ifstream in(argv[2], std::ios::ate | std::ios::binary);
    const auto len = in.tellg();
    const size_t stride = size_t(config.extent.width) * config.extent.height * 4;
    if (!in || len <= 0 || size_t(len) % stride || size_t(len) / stride < 2)
        throw std::runtime_error("Need at least two complete RGBA frames");
    in.seekg(0);
    if (std::ifstream(argv[3], std::ios::binary).good())
        throw std::runtime_error("Choose a new output filename");
    Gpu gpu;
    gpu.open(mixed, profile, requestedGpu);
    gpu.device.pairedFlow = paired;
    gpu.device.mixedFeatures = mixedFeatures;
    gpu.device.edgeGuard = guard;
    gpu.device.pyramidMode = pyramid;
    auto images = gpu.prepare(config);
    ff4::Session session(gpu.device, config, images, bytes);
    std::cerr << "Weight dots: " << (mixed ? "mixed FP16" : "FP32") << " guard=" << guard << "\n";
    std::cerr << "Pyramid: " << (session.usesTiledPyramid() ? "tiled" : "original") << "\n";
    std::cerr << "Paired flow=" << paired << " mixed features=" << mixedFeatures
              << " pre-synthesis barriers=" << session.barrierCount()
              << " allocated bytes=" << session.allocatedBytes() << "\n";
    std::ofstream out(argv[3], std::ios::binary);
    if (!out)
        throw std::runtime_error("Cannot open output");
    std::cout << "input,intermediates,compute_and_staging_ms";
    if (profile)
        std::cout << ",gpu_prepare_ms,gpu_flow_ms,gpu_synthesis_ms";
    std::cout << '\n';
    for (size_t i = 0; i < size_t(len) / stride; ++i) {
        char* data = static_cast<char*>(gpu.pixels);
        if (!in.read(data, stride))
            throw std::runtime_error("Input truncated");
        auto start = std::chrono::steady_clock::now();
        // Full, midpoint, midpoint, full. A strict alternation would only test one bank.
        const auto n = gpu.compute(session, i, alternateMidpoint && i % 4 >= 2);
        auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (n && !out.write(data + stride, n * stride))
            throw std::runtime_error("Write failed");
        std::cout << i << ',' << n << ',' << ms;
        if (profile)
            for (double duration : gpu.stageTimes(n != 0))
                std::cout << ',' << duration;
        std::cout << '\n';
    }
    out.close();
    if (!out)
        throw std::runtime_error("Failed to finish output");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
