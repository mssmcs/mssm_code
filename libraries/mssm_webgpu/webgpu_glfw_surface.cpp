#include "webgpu_glfw_surface.h"

// Don't include mssm window headers here: X11 defines macros such as None and KeyPress

#include <stdexcept>

#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#elif defined(__linux__)
#define GLFW_EXPOSE_NATIVE_X11
#define GLFW_EXPOSE_NATIVE_WAYLAND
#endif

#include <GLFW/glfw3.h>
#if defined(_WIN32) || defined(__linux__)
#include <GLFW/glfw3native.h>
#endif

#ifdef __APPLE__
#include "metal_layer.h"
#endif

namespace mssm {

namespace {

template <typename Source>
WebGpuSurfaceHandle createSurface(WGPUInstance instance, Source& source, WGPUSType type)
{
    source.chain.sType = type;
    WGPUSurfaceDescriptor descriptor{};
    descriptor.nextInChain = &source.chain;

    WebGpuSurfaceHandle surface{wgpuInstanceCreateSurface(instance, &descriptor)};
    if (!surface) {
        throw std::runtime_error("WebGPU: could not connect to the window");
    }
    return surface;
}

} // namespace

WebGpuSurfaceHandle createWebGpuSurface(WGPUInstance instance, GLFWwindow* window)
{
#if defined(_WIN32)
    WGPUSurfaceSourceWindowsHWND source{};
    source.hinstance = GetModuleHandleW(nullptr);
    source.hwnd = glfwGetWin32Window(window);
    return createSurface(instance, source, WGPUSType_SurfaceSourceWindowsHWND);
#elif defined(__linux__)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        WGPUSurfaceSourceWaylandSurface source{};
        source.display = glfwGetWaylandDisplay();
        source.surface = glfwGetWaylandWindow(window);
        return createSurface(instance, source, WGPUSType_SurfaceSourceWaylandSurface);
    }
    WGPUSurfaceSourceXlibWindow source{};
    source.display = glfwGetX11Display();
    source.window = glfwGetX11Window(window);
    return createSurface(instance, source, WGPUSType_SurfaceSourceXlibWindow);
#elif defined(__APPLE__)
    WGPUSurfaceSourceMetalLayer source{};
    source.layer = addMetalLayer(window);
    return createSurface(instance, source, WGPUSType_SurfaceSourceMetalLayer);
#else
#error "WebGPU windows aren't supported on this system yet"
#endif
}

} // namespace mssm
