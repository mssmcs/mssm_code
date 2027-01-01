#ifndef VULKSWAPCHAIN_H
#define VULKSWAPCHAIN_H

#include <vector>
#include "vulkimageview.h"

class VulkDevice;


class VulkSwapChain : public VulkHandle<VkSwapchainKHR>
{
    struct SwapChainSupportDetails {
        bool hasExtension{false};
        bool isLost{false}; // the graphics card, and then the rest is empty
        VkSurfaceCapabilitiesKHR capabilities{};
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR> presentModes;

        bool supportsSwapchain() { return hasExtension && !formats.empty() && !presentModes.empty(); }
        VkSurfaceFormatKHR chooseSurfaceFormat();
        VkExtent2D chooseSwapExtent(VkExtent2D actualWindowExtent);
        int chooseImageCount();
        VkPresentModeKHR choosePresentMode(bool vsync);
    };
private:
    //GLFWwindow* window;
    std::vector<VkImage> swapChainImages;
    VkFormat imageFormat{VK_FORMAT_UNDEFINED};
    VkExtent2D imageExtent{};
public:
    // Note: if window is minimized or the graphics card is lost, swapchain is not created (count() will be 0)
    VulkSwapChain(VulkDevice& device, VkSurfaceKHR surface, VkExtent2D actualWindowExtent, bool vsync = true);
    std::vector<VulkImageView> createImageViews() { return createImageViews(device(), swapChainImages, imageFormat); }
    VkFormat getImageFormat() const { return imageFormat; }
    VkExtent2D getImageExtent() const { return imageExtent; }
    int count() const { return swapChainImages.size(); }
    bool hasSwapChain() const { return handle != VK_NULL_HANDLE; }
private:
    static VkSwapchainKHR createSwapchain(VulkDevice& device, VkSurfaceKHR surface, VkExtent2D actualWindowExtent, bool vsync, VkSwapchainKHR oldSwapChain, VkFormat& imageFormatOut, VkExtent2D& imageExtentOut);
    static std::vector<VkImage> getSwapChainImages(VulkDevice &device, VkSwapchainKHR swapChain);
    static SwapChainSupportDetails querySwapChainSupport(VulkDevice& device, VkSurfaceKHR surface);
    static std::vector<VulkImageView> createImageViews(VulkDevice& device, const std::vector<VkImage>& images, VkFormat format);
};


#endif // VULKSWAPCHAIN_H
