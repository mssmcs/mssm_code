#include "webgpugraphicsbackend.h"

using namespace mssm;

WebGpuGraphicsBackend::WebGpuGraphicsBackend(std::string title, int width, int height)
{
    window = new WebGpuWindow(title, width, height);
    window->update(true); // creates the canvas and loaders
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
    return window->getImageLoader();
}

MeshLoader* WebGpuGraphicsBackend::getMeshLoader()
{
    return window->getMeshLoader();
}
