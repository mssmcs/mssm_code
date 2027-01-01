#ifndef GPUFRAMEBUFFER_H
#define GPUFRAMEBUFFER_H

#include <memory>

#include "gpudevice.h"

namespace mssm {

// A buffer that gets new contents every frame, and grows when they don't fit
class GpuFrameBuffer {
private:
    std::unique_ptr<GpuBuffer> buffer; // null until there is something in it
    size_t                     size{0};

public:
    // Returns true if there is a new, larger buffer
    bool write(GpuDevice& gpu, GpuBufferKind kind, const void* data, size_t numBytes);
    const GpuBuffer& get() const { return *buffer; }
};

} // namespace mssm

#endif // GPUFRAMEBUFFER_H
