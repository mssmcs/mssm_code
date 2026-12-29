#ifndef CANVASIMAGELOADER_H
#define CANVASIMAGELOADER_H

#include "canvasbackend.h"
#include "image.h"

namespace mssm {

// Images for any graphics back end that implements CanvasBackend. CanvasRenderer draws them.
//
// Images loaded from files are smoothed when they are drawn larger, unless their style is
// pixelArt. The same goes for
// images made from a vector of pixels. Images made from one color keep sharp square pixels.
class CanvasImageLoader final : public ImageLoader {
private:
    CanvasBackend&                    backend;
    std::shared_ptr<BackgroundLoader> loader{std::make_shared<BackgroundLoader>()};

public:
    // The back end must outlive the loader. Images can outlive both, but then they are empty.
    explicit CanvasImageLoader(CanvasBackend& backend) : backend{backend} {}

    // cachePixels keeps a copy of the pixels, which an image needs so you can read, change
    // or save them

    std::shared_ptr<ImageInternal> loadImg(std::string filename, bool cachePixels, ImageStyle style) override;
    std::shared_ptr<ImageInternal> createImg(int width, int height, Color c, bool cachePixels) override;

    // Copies the pixels, then deletes them with delete[]
    std::shared_ptr<ImageInternal> initImg(int width, int height, Color* pixels, bool cachePixels) override;

    std::shared_ptr<ImageInternal> copyImg(int width, int height, const Color* pixels, bool cachePixels, ImageStyle style) override;

    // Writes a PNG file
    void saveImg(std::shared_ptr<ImageInternal> img, std::string filename) override;

    std::shared_ptr<BackgroundLoader> background() override { return loader; }
    std::shared_ptr<ImageInternal> createEmptyImg(int width, int height, bool isOpaque, bool cachePixels, ImageStyle style) override;
    Loading<Image> startLoadingImg(const Image& image, std::string filename, bool cachePixels, ImageStyle style) override;
};

} // namespace mssm

#endif // CANVASIMAGELOADER_H
