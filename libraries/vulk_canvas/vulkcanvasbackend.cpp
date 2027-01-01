#include "vulkcanvasbackend.h"

#include <memory>

using namespace mssm;

VulkCanvasBackend::VulkCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout)
    : GpuCanvasBackend{std::make_unique<VulkLayer>(device, targetFormat, targetLayout)}, device{device}, layer{static_cast<VulkLayer&>(getDevice())}
{
}

void VulkCanvasBackend::setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
    targetIsDrawn = isDrawn;
}

CanvasEffect VulkCanvasBackend::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    return CanvasBackend::createEffect(code, name, blend); // throws
}

void VulkCanvasBackend::draw(const CanvasFrame& frame)
{
    // Without a target (when the window is minimized), images still have to go to the GPU.
    // Otherwise a program that keeps changing one would use more and more memory.
    const bool hasTarget = target && targetWidth > 0 && targetHeight > 0;

    layer.waitForNextFrame();
    if (device.isLost()) {
        return;
    }
    layer.startFrame();
    if (hasTarget) {
        drawFrame(frame, *layer.createTarget(target, targetWidth, targetHeight), targetWidth, targetHeight);
    }
    layer.finishFrame(hasTarget ? targetIsDrawn : VK_NULL_HANDLE);
}
