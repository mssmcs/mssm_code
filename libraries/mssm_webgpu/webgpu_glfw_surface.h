#ifndef WEBGPU_GLFW_SURFACE_H
#define WEBGPU_GLFW_SURFACE_H

#include "webgpu_handle.h"

struct GLFWwindow;

namespace mssm {

// Lets WebGPU draw to a GLFW window (Windows, Linux and Mac)
WebGpuSurfaceHandle createWebGpuSurface(WGPUInstance instance, GLFWwindow* window);

} // namespace mssm

#endif // WEBGPU_GLFW_SURFACE_H
