#ifndef GRAPHICS2D_H
#define GRAPHICS2D_H

#include <functional>
#include <memory>
#include <string>

#include "graphicsbase.h"
#include "paths.h"

namespace mssm {

// The parts of an app's Graphics object that are the same for every back end: drawing goes
// to the back end's canvas, and images go to its image loader.
//
// A back end derives its Graphics class from this and passes in the function that creates it.
template <typename WINDOW, typename CANVAS>
class Graphics2d : public GraphicsBase<WINDOW, CANVAS>, public Canvas2dWrapper, public ImageLoader
{
protected:
    using LoadBackend = std::function<GraphicsBackendBase<WINDOW, CANVAS>*(std::string title, int width, int height)>;

    ImageLoader* imageLoader;

    Graphics2d(std::string title, int width, int height, LoadBackend loadBackend)
        : GraphicsBase<WINDOW, CANVAS>(title, width, height, loadBackend),
          Canvas2dWrapper(this->backend->getCanvas1()),
          imageLoader{this->backend->getImageLoader()}
    {
    }

    // ImageLoader interface
public:
    std::shared_ptr<ImageInternal> loadImg(std::string filename, bool cachePixels, ImageStyle style) override
    {
        return imageLoader->loadImg(Paths::findAsset(filename), cachePixels, style);
    }
    std::shared_ptr<ImageInternal> createImg(int width, int height, Color c, bool cachePixels) override
    {
        return imageLoader->createImg(width, height, c, cachePixels);
    }
    std::shared_ptr<ImageInternal> initImg(int width, int height, Color* pixels, bool cachePixels) override
    {
        return imageLoader->initImg(width, height, pixels, cachePixels);
    }
    void saveImg(std::shared_ptr<ImageInternal> img, std::string filename) override
    {
        imageLoader->saveImg(img, filename);
    }
    void queueForDestruction(std::shared_ptr<ImageInternal> img) override
    {
        imageLoader->queueForDestruction(img);
    }
};

} // namespace mssm

#endif // GRAPHICS2D_H
