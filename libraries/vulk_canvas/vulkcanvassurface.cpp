#include "vulkcanvassurface.h"

#include <utility>

VulkCanvasSurface::VulkCanvasSurface(VulkDevice& device, VkSurfaceKHR surface, uint32_t width, uint32_t height)
    : device{device}, surface{surface}, isFree{device}
{
    VkFenceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence{};
    debugVkCall("vkCreateFence", device.fn.vkCreateFence(device, &info, nullptr, &fence));
    isFree.setHandle(fence);
    configure(width, height);
}

VulkCanvasSurface::~VulkCanvasSurface()
{
    device.waitForIdle();
}

void VulkCanvasSurface::configure(uint32_t newWidth, uint32_t newHeight)
{
    device.waitForIdle();
    pictures.clear();
    swapChain.reset(); // a window can only have one
    swapChain = std::make_unique<VulkSwapChain>(device, surface, VkExtent2D{newWidth, newHeight}, hasVsync);
    width = newWidth;
    height = newHeight;
    isOutdated = false;
    if (!swapChain->hasSwapChain()) {
        return; // minimized, or the graphics card is lost
    }

    for (auto& view : swapChain->createImageViews()) {
        VkSemaphoreCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkSemaphore semaphore{};
        debugVkCall("vkCreateSemaphore", device.fn.vkCreateSemaphore(device, &info, nullptr, &semaphore));
        pictures.push_back({view, VulkHandle<VkSemaphore>{device, semaphore}});
    }
}

void VulkCanvasSurface::setVsync(bool vsync)
{
    hasVsync = vsync;
    isOutdated = true; // so the next frame makes a new swap chain
}

bool VulkCanvasSurface::beginFrame(VulkCanvasBackend& backend, uint32_t newWidth, uint32_t newHeight)
{
    backend.setTarget(VK_NULL_HANDLE, 0, 0);
    if (newWidth == 0 || newHeight == 0 || device.isLost()) {
        return false;
    }
    if (isOutdated || newWidth != width || newHeight != height || !swapChain->hasSwapChain()) {
        configure(newWidth, newHeight);
    }

    // The window can change after it was configured, so try again once
    for (int tries = 0; tries < 2; tries++) {
        if (!swapChain->hasSwapChain()) {
            return false;
        }
        const VkSemaphore isFreeToDraw = backend.waitForNextFrame();
        if (device.isLost()) {
            return false;
        }
        VkResult result = device.fn.vkAcquireNextImageKHR(device, *swapChain, UINT64_MAX, isFreeToDraw, isFree, &current);
        if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) {
            if (!waitUntilFree()) {
                return false;
            }
            isOutdated = result == VK_SUBOPTIMAL_KHR; // still works for this frame
            auto extent = swapChain->getImageExtent();
            backend.setTarget(pictures[current].view, extent.width, extent.height, pictures[current].isDrawn);
            return true;
        }
        if (result != VK_ERROR_OUT_OF_DATE_KHR) {
            device.checkLost("vkAcquireNextImageKHR", result); // throws if it's something else
            return false;
        }
        configure(newWidth, newHeight);
    }
    return false;
}

// vkAcquireNextImageKHR can return before the screen is done with the picture. The graphics card
// could wait for that by itself, but some Windows drivers show the pictures through DXGI, and then
// frames come at uneven times. wgpu waits here for the same reason:
// https://github.com/gfx-rs/wgpu/issues/8310
bool VulkCanvasSurface::waitUntilFree()
{
    const VkFence fence = isFree;
    if (!device.checkLost("vkWaitForFences", device.fn.vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX))) {
        return false;
    }
    debugVkCall("vkResetFences", device.fn.vkResetFences(device, 1, &fence));
    return true;
}

void VulkCanvasSurface::present()
{
    if (device.isLost()) {
        return;
    }
    const VkSemaphore isDrawn = pictures[current].isDrawn;
    const VkSwapchainKHR handle = *swapChain;
    VkPresentInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &isDrawn;
    info.swapchainCount = 1;
    info.pSwapchains = &handle;
    info.pImageIndices = &current;
    VkResult result = device.fn.vkQueuePresentKHR(device.getPresentationQueue(), &info);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        isOutdated = true; // the next frame makes a new swap chain
    }
    else {
        device.checkLost("vkQueuePresentKHR", result);
    }
}
