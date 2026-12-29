#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "graphicsbase.h"

#include "nanovgwindow.h"

namespace mssm {

class Graphics
    : public mssm::GraphicsBase<NanovgWindow, mssm::Canvas2d>,
      public Canvas2dWrapper,
      public mssm::ImageLoader
{
protected:
    mssm::ImageLoader* m_imageLoader;
public:
    Graphics(std::string title, int width, int height);
    virtual ~Graphics() {}

    // ImageLoader interface
public:
    std::shared_ptr<mssm::ImageInternal> loadImg(std::string filename, bool cachePixels, ImageStyle style) override;
    std::shared_ptr<mssm::ImageInternal> createImg(int width,
                                                   int height,
                                                   Color c,
                                                   bool cachePixels) override;
    std::shared_ptr<mssm::ImageInternal> initImg(int width,
                                                 int height,
                                                 Color *pixels,
                                                 bool cachePixels) override;
    std::shared_ptr<mssm::ImageInternal> copyImg(int width, int height, const Color* pixels, bool cachePixels, ImageStyle style) override;
    void saveImg(std::shared_ptr<mssm::ImageInternal> img, std::string filename) override;

};

}

#endif // GRAPHICS_H
