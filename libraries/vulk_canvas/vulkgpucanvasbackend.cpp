#include "vulkgpucanvasbackend.h"

#include <memory>

using namespace mssm;

VulkGpuCanvasBackend::VulkGpuCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout)
    : GpuCanvasBackend{std::make_unique<VulkLayer>(device, targetFormat, targetLayout)}, layer{static_cast<VulkLayer&>(getDevice())}
{
}

void VulkGpuCanvasBackend::setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
    targetIsDrawn = isDrawn;
}

CanvasEffect VulkGpuCanvasBackend::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    return CanvasBackend::createEffect(code, name, blend); // throws
}

void VulkGpuCanvasBackend::draw(const CanvasFrame& frame)
{
    // Without a target (when the window is minimized), images still have to go to the GPU.
    // Otherwise a program that keeps changing one would use more and more memory.
    const bool hasTarget = target && targetWidth > 0 && targetHeight > 0;

    layer.startFrame();
    if (hasTarget) {
        drawFrame(frame, *layer.createTarget(target, targetWidth, targetHeight), targetWidth, targetHeight);
    }
    layer.finishFrame(hasTarget ? targetIsDrawn : VK_NULL_HANDLE);
}
