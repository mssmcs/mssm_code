#include "graphics.h"
#include "nanovggraphicsbackend.h"

using namespace mssm;

GraphicsBackendBase<NanovgWindow, mssm::Canvas2d> *loadGraphicsBackend2d(std::string title,
                                                                         int width,
                                                                         int height)
{
    return new NanovgGraphicsBackend(title, width, height);
}


Graphics::Graphics(std::string title, int width, int height)
    : GraphicsBase(title, width, height,loadGraphicsBackend2d),
    Canvas2dWrapper(backend->getCanvas1())
{
    m_imageLoader = backend->getImageLoader();
}

std::shared_ptr<mssm::ImageInternal> mssm::Graphics::loadImg(std::string filename, bool cachePixels, ImageStyle style)
{
    return m_imageLoader->loadImg(Paths::findAsset(filename), cachePixels, style);
}

std::shared_ptr<mssm::ImageInternal> mssm::Graphics::createImg(int width,
                                                               int height,
                                                               Color c,
                                                               bool cachePixels)
{
    return m_imageLoader->createImg(width, height, c, cachePixels);
}

std::shared_ptr<mssm::ImageInternal> mssm::Graphics::initImg(int width,
                                                             int height,
                                                             Color *pixels,
                                                             bool cachePixels)
{
    return m_imageLoader->initImg(width, height, pixels, cachePixels);
}

std::shared_ptr<mssm::ImageInternal> mssm::Graphics::copyImg(int width, int height, const Color* pixels, bool cachePixels, ImageStyle style)
{
    return m_imageLoader->copyImg(width, height, pixels, cachePixels, style);
}

void mssm::Graphics::saveImg(std::shared_ptr<mssm::ImageInternal> img, std::string filename)
{
    m_imageLoader->saveImg(img, filename);
}


