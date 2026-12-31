#ifndef WEBGPU_DRAWING_TIMER_H
#define WEBGPU_DRAWING_TIMER_H

#include <array>
#include <memory>

#include "webgpu_context.h"

namespace mssm {

// Measures how long the graphics card works on each frame. A frame's time is known a few frames later.
class WebGpuDrawingTimer {
private:
    struct Results; // what the callbacks need, even if this object is gone by then

    WebGpuContext&           context;
    WebGpuQuerySet           times;    // one for the start and one for the end
    WebGpuBuffer             resolved; // the graphics card can't write to a buffer that the program can read
    std::shared_ptr<Results> results;
    size_t                   slot; // which of the results is for this frame

    void writeTime(WGPUCommandEncoder encoder, uint32_t which);

public:
    // The context must outlive this, and canMeasureDrawing must be true
    explicit WebGpuDrawingTimer(WebGpuContext& context);

    void start(WGPUCommandEncoder encoder); // before all of the frame's other commands
    void finish(WGPUCommandEncoder encoder); // after them
    void wasSubmitted();

    // Of the last frame that is known to be done, or 0
    double getMs() const;
};

} // namespace mssm

#endif // WEBGPU_DRAWING_TIMER_H
