#ifndef GPUSHADERS_H
#define GPUSHADERS_H

#include "gpudevice.h"

// The code of the shaders, from the files in the shaders folder. To add a file, also add it to
// ShaderFiles.cmake. One that is a shader of its own needs a line here too, with the same name.
//
// After a change, they have to be translated for Vulkan again. See TranslateShaders.cmake.
namespace mssm::shaders {

extern const GpuShaderCode canvas2d;
extern const GpuShaderCode copy;
extern const GpuShaderCode halo;
extern const GpuShaderCode occlusion;
extern const GpuShaderCode scene; // for 3D, from all files in shaders/scene

extern const char* const effect;  // goes after a program's own effect, in WGSL

} // namespace mssm::shaders

#endif // GPUSHADERS_H
