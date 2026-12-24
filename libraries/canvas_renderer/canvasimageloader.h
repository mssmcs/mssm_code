#ifndef CANVASIMAGELOADER_H
#define CANVASIMAGELOADER_H

#include "canvasbackend.h"
#include "image.h"

namespace mssm {

// Images for any graphics back end that implements CanvasBackend. CanvasRenderer draws them.
//
// Images loaded from files are smoothed when they are drawn larger, unless their style is
// pixelArt. Images made from
// colors or pixels keep sharp square pixels.
class CanvasImageLoader final : public ImageLoader {
private:
    CanvasBackend& backend;

public:
    // The back end must outlive the loader and all of its images
    explicit CanvasImageLoader(CanvasBackend& backend) : backend{backend} {}

    // cachePixels keeps a copy of the pixels, which an image needs so you can read, change
    // or save them

    std::shared_ptr<ImageInternal> loadImg(std::string filename, bool cachePixels, ImageStyle style) override;
    std::shared_ptr<ImageInternal> createImg(int width, int height, Color c, bool cachePixels) override;

    // Copies the pixels, then deletes them with delete[]
    std::shared_ptr<ImageInternal> initImg(int width, int height, Color* pixels, bool cachePixels) override;

    // Writes a PNG file
    void saveImg(std::shared_ptr<ImageInternal> img, std::string filename) override;

    // Nothing to do, because CanvasRenderer keeps the images it draws until they are on screen
    void queueForDestruction(std::shared_ptr<ImageInternal> /*img*/) override {}
};

} // namespace mssm

#endif // CANVASIMAGELOADER_H
