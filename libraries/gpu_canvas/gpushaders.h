#ifndef GPUSHADERS_H
#define GPUSHADERS_H

// The WGSL code of the shaders, from the files in the shaders folder. To add a file, also add it to
// CMakeLists.txt. One that is a shader of its own needs a line here too, with the same name.
namespace mssm::shaders {

extern const char* const canvas2d;
extern const char* const effect;
extern const char* const copy;
extern const char* const halo;
extern const char* const occlusion;
extern const char* const scene; // for 3D, from all files in shaders/scene

} // namespace mssm::shaders

#endif // GPUSHADERS_H
