#ifndef VULKDRAWER_H
#define VULKDRAWER_H

#include <cstdint>

#include "volk.h"

// What VulkCanvasSurface needs from a back end that draws to its window. There are two for now: the
// old VulkCanvasBackend, and VulkGpuCanvasBackend.
class VulkDrawer
{
public:
    virtual ~VulkDrawer() = default;

    // Where to draw the next frame, or null for nowhere. The size is in pixels. If isDrawn is given,
    // drawing waits for the semaphore from waitForNextFrame, and signals this one when it's done.
    virtual void setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn = VK_NULL_HANDLE) = 0;

    // Waits until the next frame can be made. Returns the semaphore that it waits for before it draws.
    virtual VkSemaphore waitForNextFrame() = 0;
};

#endif // VULKDRAWER_H
