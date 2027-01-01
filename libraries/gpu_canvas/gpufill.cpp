#include "gpufill.h"

namespace mssm {

void fillTexture(GpuDevice& gpu, const GpuPassInfo::Color& to, const GpuPipeline& pipeline, const GpuBindings& from)
{
    auto pass = gpu.beginPass({.colors = {to}});
    pass->setPipeline(pipeline);
    pass->setBindings(0, from);
    pass->draw({0, 3}); // one triangle that is larger than the texture
}

} // namespace mssm
