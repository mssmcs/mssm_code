#include "webgpu_drawing_timer.h"

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <utility>

#include <webgpu/wgpu.h>

namespace mssm {

namespace {

constexpr uint64_t NumBytes = 2 * sizeof(uint64_t);

WebGpuBuffer createBuffer(WGPUDevice device, WGPUBufferUsage usage)
{
    WGPUBufferDescriptor descriptor{};
    descriptor.usage = usage;
    descriptor.size = NumBytes;
    return WebGpuBuffer{wgpuDeviceCreateBuffer(device, &descriptor)};
}

} // namespace

struct WebGpuDrawingTimer::Results {
    struct Slot {
        WebGpuBuffer buffer;
        bool         isInUse{false}; // until its frame is done
    };
    std::array<Slot, 4> slots; // more than the frames that can wait for the graphics card
    double              msPerTick{0};
    double              ms{0};
};

WebGpuDrawingTimer::WebGpuDrawingTimer(WebGpuContext& context) : context{context}, results{std::make_shared<Results>()}, slot{results->slots.size()}
{
    WGPUDevice             device = context.getDevice();
    WGPUQuerySetDescriptor descriptor{};
    descriptor.type = WGPUQueryType_Timestamp;
    descriptor.count = 2;
    times.reset(wgpuDeviceCreateQuerySet(device, &descriptor));
    resolved = createBuffer(device, WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc);
    for (auto& each : results->slots) {
        each.buffer = createBuffer(device, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    }
    results->msPerTick = wgpuQueueGetTimestampPeriod(context.getQueue()) / 1e6;
}

// WebGPU can only write the time at the start or end of a pass, so this makes one that does nothing else
void WebGpuDrawingTimer::writeTime(WGPUCommandEncoder encoder, uint32_t which)
{
    WGPUPassTimestampWrites writes{};
    writes.querySet = times.get();
    writes.beginningOfPassWriteIndex = WGPU_QUERY_SET_INDEX_UNDEFINED;
    writes.endOfPassWriteIndex = which;
    WGPUComputePassDescriptor descriptor{};
    descriptor.timestampWrites = &writes;
    WebGpuComputePass pass{wgpuCommandEncoderBeginComputePass(encoder, &descriptor)};
    wgpuComputePassEncoderEnd(pass.get());
}

void WebGpuDrawingTimer::start(WGPUCommandEncoder encoder)
{
    wgpuInstanceProcessEvents(context.getInstance()); // calls the callbacks of frames that are done
    slot = 0;
    while (slot < results->slots.size() && results->slots[slot].isInUse) {
        slot++;
    }
    if (slot < results->slots.size()) { // otherwise this frame isn't measured
        writeTime(encoder, 0);
    }
}

void WebGpuDrawingTimer::finish(WGPUCommandEncoder encoder)
{
    if (slot < results->slots.size()) {
        writeTime(encoder, 1);
        wgpuCommandEncoderResolveQuerySet(encoder, times.get(), 0, 2, resolved.get(), 0);
        wgpuCommandEncoderCopyBufferToBuffer(encoder, resolved.get(), 0, results->slots[slot].buffer.get(), 0, NumBytes);
    }
}

void WebGpuDrawingTimer::wasSubmitted()
{
    if (slot == results->slots.size()) {
        return;
    }
    struct Waiting {
        std::shared_ptr<Results> results;
        size_t                   slot;
    };
    WGPUBufferMapCallbackInfo onMapped{};
    onMapped.mode = WGPUCallbackMode_AllowProcessEvents;
    onMapped.userdata1 = new Waiting{results, slot}; // the callback deletes it
    onMapped.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata, void*) {
        const std::unique_ptr<Waiting> waiting{static_cast<Waiting*>(userdata)};
        auto& results = *waiting->results;
        auto& done = results.slots[waiting->slot];
        if (status != WGPUMapAsyncStatus_Success) {
            return; // the connection is gone
        }
        uint64_t ticks[2]{};
        if (const void* mapped = wgpuBufferGetConstMappedRange(done.buffer.get(), 0, NumBytes)) {
            std::memcpy(ticks, mapped, NumBytes);
        }
        wgpuBufferUnmap(done.buffer.get());
        done.isInUse = false;
        if (ticks[1] > ticks[0]) { // the clock can start over
            results.ms = static_cast<double>(ticks[1] - ticks[0]) * results.msPerTick;
        }
    };
    results->slots[slot].isInUse = true;
    wgpuBufferMapAsync(results->slots[slot].buffer.get(), WGPUMapMode_Read, 0, NumBytes, onMapped);
}

double WebGpuDrawingTimer::getMs() const
{
    return results->ms;
}

} // namespace mssm
