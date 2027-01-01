#ifndef GPUFILL_H
#define GPUFILL_H

#include "gpudevice.h"

namespace mssm {

// Fills a texture, or one of its sizes, with what a shader makes from the bindings
void fillTexture(GpuDevice& gpu, const GpuPassInfo::Color& to, const GpuPipeline& pipeline, const GpuBindings& from);

} // namespace mssm

#endif // GPUFILL_H
