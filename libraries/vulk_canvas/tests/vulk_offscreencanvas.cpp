#include "vulk_offscreencanvas.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

#include "paths.h"
#include "vulkbuffer.h"
#include "vulkcanvasbackend.h"
#include "vulkcommandbuffers.h"
#include "vulkgpucanvasbackend.h"
#include "vulkimageview.h"
#include "vulkmemory.h"

using namespace mssm;

// VulkShaders needs this from the program
std::string findVulkanShader(const std::string& filename)
{
    return Paths::findAsset("vulkan/" + filename);
}

namespace {

constexpr VkFormat Format = VK_FORMAT_R8G8B8A8_UNORM;

void set(const char* variable, const char* value)
{
#ifdef _WIN32
    _putenv_s(variable, value);
#else
    setenv(variable, value, 1);
#endif
}

} // namespace

VulkOffscreenCanvas::VulkOffscreenCanvas()
{
    // Also throw an error if two frames use the same memory at once. The name depends on the
    // version of the validation layers.
    set("VK_LAYER_VALIDATE_SYNC", "1");
    set("VK_VALIDATION_VALIDATE_SYNC", "1");

    try {
        instance = std::make_unique<VulkInstance>(std::vector<const char*>{});
        device = std::make_unique<VulkDevice>(*instance, VK_NULL_HANDLE, std::vector<const char*>{});
    }
    catch (const std::runtime_error& e) {
        throw NoGpu(e.what());
    }
#ifdef SHARED_RENDERER
    using Backend = VulkGpuCanvasBackend;
#else
    using Backend = VulkCanvasBackend;
#endif
    auto created = std::make_unique<Backend>(*device, Format, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    drawer = created.get();
    vulkan = std::move(created);
}

std::vector<Color> VulkOffscreenCanvas::draw(int width, int height, const std::function<void()>& drawFrame)
{
    auto w = static_cast<uint32_t>(width);
    auto h = static_cast<uint32_t>(height);

    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = Format;
    info.extent = {w, h, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VkImage newImage{};
    debugVkCall("vkCreateImage", device->fn.vkCreateImage(*device, &info, nullptr, &newImage));
    VulkMemory memory;
    VulkHandle<VkImage> image{*device, newImage};
    VkMemoryRequirements needs{};
    device->fn.vkGetImageMemoryRequirements(*device, image, &needs);
    memory.initMemory(*device, needs.size, needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    debugVkCall("vkBindImageMemory", device->fn.vkBindImageMemory(*device, image, memory, 0));
    VulkImageView view{*device, image, Format, VK_IMAGE_ASPECT_COLOR_BIT};

    drawer->setTarget(view, w, h);
    drawFrame();
    drawer->setTarget(VK_NULL_HANDLE, 0, 0);
    device->waitForIdle();

    VulkRawBuffer buffer{*device, VkDeviceSize{w} * h * sizeof(Color), VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VulkCommandPool commandPool{*device};
    VulkCommandBuffer::oneTimeCommmand(commandPool, [&](VulkDevice& gpu, VulkCommandBuffer& commands) {
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {w, h, 1};
        gpu.fn.vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
    });
    std::vector<Color> pixels(static_cast<size_t>(w) * h);
    std::memcpy(pixels.data(), buffer.mapRaw<Color>(), pixels.size() * sizeof(Color));
    return pixels;
}

bool VulkOffscreenCanvas::mustClipExactly() const
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(*device, &properties);
    return std::string{properties.deviceName}.find("llvmpipe") == std::string::npos;
}

std::unique_ptr<OffscreenCanvas> createOffscreenCanvas()
{
    return std::make_unique<VulkOffscreenCanvas>();
}
