#include "vulkswapchain.h"
#include "vulkdevice.h"
#include "vulkutil.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

VulkSwapChain::VulkSwapChain(VulkDevice &device, VkSurfaceKHR surface, VkExtent2D actualWindowExtent, bool vsync)
    : VulkHandle<VkSwapchainKHR>(device) //, window(window)
{
    handle = createSwapchain(device, surface, actualWindowExtent, vsync, VK_NULL_HANDLE, imageFormat, imageExtent);
    if (handle) {
        swapChainImages = getSwapChainImages(device, handle);
    }
    else {
        // if window is minimized or the graphics card is lost, swapchain is not created
    }
}


VkSwapchainKHR VulkSwapChain::createSwapchain(VulkDevice &device,
                                              VkSurfaceKHR surface,
                                              VkExtent2D actualWindowExtent,
                                              bool vsync,
                                              VkSwapchainKHR oldSwapChain,
                                              VkFormat &imageFormatOut,
                                              VkExtent2D &imageExtentOut)
{
    auto supportDetails = querySwapChainSupport(device, surface);

    if (supportDetails.isLost) {
        return {};
    }
    if (!supportDetails.supportsSwapchain()) {
        throw std::runtime_error("surface doesn't support swapchain!");
    }

    QueueIndices queueIndices = VulkDevice::findQueueFamilies(device, surface);

    VkSurfaceFormatKHR surfaceFormat = supportDetails.chooseSurfaceFormat();

    imageFormatOut = surfaceFormat.format;
    imageExtentOut= supportDetails.chooseSwapExtent(actualWindowExtent);

    if (imageExtentOut.width == 0 || imageExtentOut.height == 0) {
        return {}; // window minimized
    }


    int imageCount = supportDetails.chooseImageCount();

    // // https://stackoverflow.com/questions/64150186/lets-get-swapchains-image-count-straight

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = imageFormatOut;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = imageExtentOut;
    createInfo.imageArrayLayers = 1; // always 1 unless stereoscopic 3D application
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; // VK_IMAGE_USAGE_TRANSFER_DST_BIT for post-processing

    uint32_t queueFamilyIndices[] = {queueIndices.graphicsFamily.value(), queueIndices.presentationFamily.value()};

    if (queueIndices.graphicsFamily != queueIndices.presentationFamily) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = queueFamilyIndices;
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.queueFamilyIndexCount = 0;     // Optional
        createInfo.pQueueFamilyIndices = nullptr; // Optional
    }

    createInfo.preTransform = supportDetails.capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;

    createInfo.presentMode = supportDetails.choosePresentMode(vsync);

    createInfo.clipped = VK_TRUE;

    createInfo.oldSwapchain = oldSwapChain;

    VkSwapchainKHR newSwapChain;

    if (!device.checkLost("vkCreateSwapchainKHR", device.fn.vkCreateSwapchainKHR(device, &createInfo, nullptr, &newSwapChain))) {
        return {};
    }

    if (oldSwapChain) {
        device.fn.vkDestroySwapchainKHR(device, oldSwapChain, nullptr);
    }

    return newSwapChain;
}

std::vector<VkImage> VulkSwapChain::getSwapChainImages(VulkDevice& device, VkSwapchainKHR swapChain)
{
    return getVulkArray<VulkDevice&, VkSwapchainKHR, VkImage>(device, swapChain, device.fn.vkGetSwapchainImagesKHR);
}

VulkSwapChain::SwapChainSupportDetails VulkSwapChain::querySwapChainSupport(VulkDevice& device, VkSurfaceKHR surface)
{
    VulkSwapChain::SwapChainSupportDetails details;

    details.hasExtension = VulkDevice::hasAllExtensions(device, {VK_KHR_SWAPCHAIN_EXTENSION_NAME});

    if (!details.hasExtension) {
        return details;
    }

    details.isLost = !device.checkLost("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities));
    if (details.isLost) {
        return details;
    }

    details.formats = getVulkArray<VkPhysicalDevice, VkSurfaceKHR, VkSurfaceFormatKHR>(device, surface, vkGetPhysicalDeviceSurfaceFormatsKHR);
    details.presentModes = getVulkArray<VkPhysicalDevice, VkSurfaceKHR, VkPresentModeKHR>(device, surface, vkGetPhysicalDeviceSurfacePresentModesKHR);

    return details;
}

std::vector<VulkImageView> VulkSwapChain::createImageViews(VulkDevice &device, const std::vector<VkImage> &images, VkFormat format)
{
    std::vector<VulkImageView> views;

    for (size_t i = 0; i < images.size(); i++) {
        VulkImageView view(device, images[i], format, VK_IMAGE_ASPECT_COLOR_BIT);
        views.push_back(view);
    }

    return views;
}

VkSurfaceFormatKHR VulkSwapChain::SwapChainSupportDetails::chooseSurfaceFormat()
{
    if (formats.empty()) {
        throw std::runtime_error("no formats available in chooseSwapSurfaceFormat");
    }

    // Not an _SRGB format, because the GPU would brighten every color that is drawn to it.
    // mssm::Color already has the values that the screen expects.
    for (VkFormat wanted : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}) {
        for (const auto &availableFormat : formats) {
            if (availableFormat.format == wanted
                && availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                return availableFormat;
            }
        }
    }

    return formats[0];
}



VkExtent2D VulkSwapChain::SwapChainSupportDetails::chooseSwapExtent(VkExtent2D actualWindowExtent)
{
    if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
        return capabilities.currentExtent;
    }



    actualWindowExtent.width = std::clamp(actualWindowExtent.width,
                                          capabilities.minImageExtent.width,
                                          capabilities.maxImageExtent.width);
    actualWindowExtent.height = std::clamp(actualWindowExtent.height,
                                           capabilities.minImageExtent.height,
                                           capabilities.maxImageExtent.height);

    return actualWindowExtent;
}

int VulkSwapChain::SwapChainSupportDetails::chooseImageCount()
{
    uint32_t imageCount = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }
    return imageCount;
}

VkPresentModeKHR VulkSwapChain::SwapChainSupportDetails::choosePresentMode(bool vsync)
{
    if (!vsync) {
        for (VkPresentModeKHR wanted : {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR}) {
            if (std::ranges::find(presentModes, wanted) != presentModes.end()) {
                return wanted;
            }
        }
    }

    // Waits for the monitor, like the other back ends. Mailbox would run the draw loop as fast as
    // it can, so anything that moves a fixed distance per frame would go much too fast. Every
    // driver supports FIFO.
    return VK_PRESENT_MODE_FIFO_KHR;
}
