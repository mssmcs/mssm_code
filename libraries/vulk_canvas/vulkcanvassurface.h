#ifndef VULKCANVASSURFACE_H
#define VULKCANVASSURFACE_H

#include <cstdint>
#include <memory>
#include <vector>

#include "vulkcanvasbackend.h"
#include "vulkdevice.h"
#include "vulkimageview.h"
#include "vulkswapchain.h"

// The part of a window that VulkCanvasBackend draws to. For each frame: call beginFrame, draw
// with the back end, then call present.
class VulkCanvasSurface
{
    // One of the pictures that the window shows in turn
    struct Picture {
        VulkImageView view;
        VulkHandle<VkSemaphore> isDrawn;
    };

    VulkDevice& device;
    const VkSurfaceKHR surface;
    VulkHandle<VkFence> isFree; // the picture that beginFrame got
    std::unique_ptr<VulkSwapChain> swapChain;
    std::vector<Picture> pictures;
    uint32_t current{0};
    uint32_t width{0}; // what the swap chain was made for
    uint32_t height{0};
    bool isOutdated{false};
    bool hasVsync{true};

public:
    // Both must outlive this object. The surface is the window's.
    VulkCanvasSurface(VulkDevice& device, VkSurfaceKHR surface, uint32_t width, uint32_t height);
    ~VulkCanvasSurface();

    // Sets the back end's target. The size is in pixels. Returns false if there is nothing to
    // draw to this time, for example because the window is minimized or the
    // graphics card is lost.
    bool beginFrame(VulkCanvasBackend& backend, uint32_t newWidth, uint32_t newHeight);

    // Shows the frame
    void present();

    // Whether frames wait for the monitor's refresh, as they do at first. Without that, a frame can
    // replace the one before while the monitor shows it. Call this between frames.
    void setVsync(bool vsync);

    VkFormat getFormat() const { return swapChain->getImageFormat(); }

private:
    void configure(uint32_t newWidth, uint32_t newHeight);
    bool waitUntilFree(); // false if the graphics card is lost
};

#endif // VULKCANVASSURFACE_H
