#ifndef VULKCANVASBACKEND_H
#define VULKCANVASBACKEND_H

#include "gpucanvasbackend.h"
#include "vulkdevice.h"
#include "vulklayer.h"

// Draws a CanvasRenderer's frames with Vulkan, using the drawing code and the shaders in gpu_canvas, which
// WebGPU uses too. This is what mssm_graphics_vulk uses.
class VulkCanvasBackend : public mssm::GpuCanvasBackend
{
    VulkDevice& device;
    VulkLayer&  layer; // GpuCanvasBackend keeps it

    VkImageView target{};
    uint32_t    targetWidth{0};
    uint32_t    targetHeight{0};
    VkSemaphore targetIsDrawn{};

public:
    // As for VulkLayer
    VulkCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout);

    // Where to draw the next frames, or null for nowhere. The size is in pixels.
    //
    // A window's picture is only used for one frame. It can still be on the screen when the frame starts, so
    // with isDrawn, drawing waits for the semaphore from waitForNextFrame. isDrawn is signaled when the
    // picture can be shown.
    void setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn = VK_NULL_HANDLE);

    // Waits until the GPU is done with the frame before the last one. Returns the semaphore to signal when
    // the window's next picture is free.
    VkSemaphore waitForNextFrame() { return layer.waitForNextFrame(); }

    // Does nothing once the graphics card is lost. See VulkDevice::isLost.
    void draw(const mssm::CanvasFrame& frame) override;
    void measureDrawing() override { layer.measureDrawing(); }
    double getDrawingMs() const override { return layer.getDrawingMs(); }

    // A program's own effects are WGSL, which Vulkan can't read
    bool hasEffects() const override { return false; }
    mssm::CanvasEffect createEffect(const std::string& code, const std::string& name, mssm::EffectBlend blend) override;
};

#endif // VULKCANVASBACKEND_H
