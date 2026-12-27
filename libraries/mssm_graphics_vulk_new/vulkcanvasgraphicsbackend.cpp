#include "vulkcanvasgraphicsbackend.h"

using namespace mssm;

VulkCanvasGraphicsBackend::VulkCanvasGraphicsBackend(std::string title, int width, int height)
{
    window = new VulkCanvasWindow(title, width, height);
    window->update(true); // creates the canvas and loaders
    canvas = window->getCanvas();
}

VulkCanvasGraphicsBackend::~VulkCanvasGraphicsBackend()
{
    delete window;
}

void VulkCanvasGraphicsBackend::setCursor(CoreWindowCursor cursor)
{
    window->setCursor(cursor);
}

ImageLoader* VulkCanvasGraphicsBackend::getImageLoader()
{
    return window->getImageLoader();
}

MeshLoader* VulkCanvasGraphicsBackend::getMeshLoader()
{
    return window->getMeshLoader();
}
