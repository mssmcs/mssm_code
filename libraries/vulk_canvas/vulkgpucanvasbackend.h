#ifndef VULKGPUCANVASBACKEND_H
#define VULKGPUCANVASBACKEND_H

#include "gpucanvasbackend.h"
#include "vulkdevice.h"
#include "vulkdrawer.h"
#include "vulklayer.h"

// Draws a CanvasRenderer's frames with Vulkan, using the drawing code and the shaders in gpu_canvas, which
// WebGPU uses too. It will replace VulkCanvasBackend, which has its own.
class VulkGpuCanvasBackend : public mssm::GpuCanvasBackend, public VulkDrawer
{
    VulkLayer& layer; // GpuCanvasBackend keeps it

    VkImageView target{};
    uint32_t    targetWidth{0};
    uint32_t    targetHeight{0};
    VkSemaphore targetIsDrawn{};

public:
    // As for VulkLayer
    VulkGpuCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout);

    void setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn = VK_NULL_HANDLE) override;
    VkSemaphore waitForNextFrame() override { return layer.waitForNextFrame(); }

    void draw(const mssm::CanvasFrame& frame) override;
    void measureDrawing() override { layer.measureDrawing(); }
    double getDrawingMs() const override { return layer.getDrawingMs(); }

    // A program's own effects are WGSL, which Vulkan can't read
    bool hasEffects() const override { return false; }
    mssm::CanvasEffect createEffect(const std::string& code, const std::string& name, mssm::EffectBlend blend) override;
};

#endif // VULKGPUCANVASBACKEND_H
