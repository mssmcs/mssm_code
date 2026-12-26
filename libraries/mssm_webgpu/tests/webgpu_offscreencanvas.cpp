#include "canvasbackendtest.h"
#include "offscreenimage.h"
#include "webgpu_canvas_backend.h"
#include "webgpu_context.h"

using namespace mssm;

namespace {

class WebGpuOffscreenCanvas : public OffscreenCanvas
{
    WebGpuContext context;
    std::unique_ptr<WebGpuCanvasBackend> webGpu;

public:
    WebGpuOffscreenCanvas()
    {
        try {
            context.connect();
        }
        catch (const std::runtime_error& e) {
            throw NoGpu(e.what());
        }
        webGpu = std::make_unique<WebGpuCanvasBackend>(context, OffscreenImage::Format);
    }

    CanvasBackend& backend() override { return *webGpu; }

    std::vector<Color> draw(int width, int height, const std::function<void()>& drawFrame) override
    {
        OffscreenImage image(context, width, height);
        webGpu->setTarget(image.view(), image.width, image.height);
        drawFrame();
        return image.read();
    }

    bool mustClipExactly() const override { return context.description().find("llvmpipe") == std::string::npos; }
};

} // namespace

std::unique_ptr<OffscreenCanvas> createOffscreenCanvas()
{
    return std::make_unique<WebGpuOffscreenCanvas>();
}
