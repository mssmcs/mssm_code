#include "gpuframebuffer.h"

#include <algorithm>

namespace mssm {

bool GpuFrameBuffer::write(GpuDevice& gpu, GpuBufferKind kind, const void* data, size_t numBytes)
{
    if (numBytes == 0) {
        return false;
    }
    const bool mustGrow = numBytes > size;
    if (mustGrow) {
        // Leave room to grow, so this doesn't happen every frame
        size = std::max<size_t>(numBytes * 2, 20000);
        buffer = gpu.createBuffer(kind, size);
    }
    gpu.writeBuffer(*buffer, data, numBytes);
    return mustGrow;
}

} // namespace mssm
