#ifndef VULKLASTINGBACKEND_H
#define VULKLASTINGBACKEND_H

#include <memory>
#include <utility>

#include "gpulastingbackend.h"
#include "vulkcanvasbackend.h"

// A VulkCanvasBackend that can move to a new VulkDevice. See GpuLastingBackend.
class VulkLastingBackend : public mssm::GpuLastingBackend
{
public:
    explicit VulkLastingBackend(std::unique_ptr<VulkCanvasBackend> backend) : GpuLastingBackend{std::move(backend)} {}

    void reconnect(std::unique_ptr<VulkCanvasBackend> restored) { GpuLastingBackend::reconnect(std::move(restored)); }

    // The one that draws now. Throws if there is no connection.
    VulkCanvasBackend& current() const { return static_cast<VulkCanvasBackend&>(connected()); }
};

#endif // VULKLASTINGBACKEND_H
