#ifndef VULK_OFFSCREENCANVAS_H
#define VULK_OFFSCREENCANVAS_H

#include <memory>

#include "canvasbackendtest.h"
#include "vulkdevice.h"
#include "vulkdrawer.h"
#include "vulkinstance.h"

// Vulkan without a window. In Debug, any mistake that the validation layers notice is an error.
// With SHARED_RENDERER, this has VulkGpuCanvasBackend, and otherwise VulkCanvasBackend.
class VulkOffscreenCanvas : public OffscreenCanvas
{
    std::unique_ptr<VulkInstance> instance;
    std::unique_ptr<VulkDevice> device;
    std::unique_ptr<mssm::CanvasBackend> vulkan;
    VulkDrawer* drawer; // the same one

public:
    VulkOffscreenCanvas();

    mssm::CanvasBackend& backend() override { return *vulkan; }
    std::vector<mssm::Color> draw(int width, int height, const std::function<void()>& drawFrame) override;
    bool mustClipExactly() const override;
};

#endif // VULK_OFFSCREENCANVAS_H
