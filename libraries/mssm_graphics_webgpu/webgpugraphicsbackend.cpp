#include "webgpugraphicsbackend.h"

#include <stdexcept>

using namespace mssm;

namespace {

// Images come in a later step. Until then, say so instead of crashing.
class NoImages : public ImageLoader
{
    [[noreturn]] static void fail()
    {
        throw std::runtime_error("The WebGPU back end can't use images yet");
    }
public:
    std::shared_ptr<ImageInternal> loadImg(std::string, bool) override { fail(); }
    std::shared_ptr<ImageInternal> createImg(int, int, Color, bool) override { fail(); }
    std::shared_ptr<ImageInternal> initImg(int, int, Color*, bool) override { fail(); }
    void saveImg(std::shared_ptr<ImageInternal>, std::string) override { fail(); }
    void queueForDestruction(std::shared_ptr<ImageInternal>) override {}
};

} // namespace

WebGpuGraphicsBackend::WebGpuGraphicsBackend(std::string title, int width, int height)
{
    window = new WebGpuWindow(title, width, height);
    window->update(true); // creates the canvas
    canvas = window->getCanvas();
}

WebGpuGraphicsBackend::~WebGpuGraphicsBackend()
{
    delete window;
}

void WebGpuGraphicsBackend::setCursor(CoreWindowCursor cursor)
{
    window->setCursor(cursor);
}

ImageLoader* WebGpuGraphicsBackend::getImageLoader()
{
    static NoImages noImages;
    return &noImages;
}

MeshLoader* WebGpuGraphicsBackend::getMeshLoader()
{
    return nullptr;
}
