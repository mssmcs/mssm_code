#include "canvasimageloader.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <vector>

#include "stb_image.h"
#include "stb_image_write.h"

namespace mssm {

namespace {

class CanvasImage : public ImageInternal {
private:
    std::weak_ptr<CanvasBackend> weakBackend;
    TextureId                    texture;
    std::vector<Color>           cached;
    bool                         opaque{false};

    void upload(const Color* newPixels)
    {
        opaque = std::all_of(newPixels, newPixels + static_cast<size_t>(w) * h, [](const Color& c) { return c.a == 255; });
        if (auto backend = weakBackend.lock()) {
            backend->updateTexture(texture, {0, 0, w, h}, newPixels, w * static_cast<int>(sizeof(Color)));
        }
    }

    void updatePixels() override
    {
        if (!pixels) {
            throw std::runtime_error("To change an image's pixels, create it with cachePixels set to true");
        }
        upload(pixels);
    }

public:
    CanvasImage(CanvasBackend& backend, int width, int height, const Color* newPixels, bool cachePixels, TextureFilter filter)
        : weakBackend{backend.weak()}
    {
        if (width <= 0 || height <= 0) {
            throw std::runtime_error("An image's width and height must be more than 0");
        }
        w = width;
        h = height;
        texture = backend.createTexture(width, height, TextureFormat::RGBA, filter);
        upload(newPixels);
        if (cachePixels) {
            cached.assign(newPixels, newPixels + static_cast<size_t>(width) * height);
            pixels = cached.data();
        }
    }
    ~CanvasImage() override
    {
        if (auto backend = weakBackend.lock()) {
            backend->destroyTexture(texture);
        }
    }

    CanvasImage(const CanvasImage&) = delete;
    CanvasImage& operator=(const CanvasImage&) = delete;

    uint32_t textureIndex() const override { return texture; }
    bool isOpaque() const override { return opaque; }
};

} // namespace

std::shared_ptr<ImageInternal> CanvasImageLoader::loadImg(std::string filename, bool cachePixels, ImageStyle style)
{
    static_assert(sizeof(Color) == 4, "stb_image gives 4 bytes per pixel");

    int width{};
    int height{};
    int channelsInFile{};
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
        stbi_load(filename.c_str(), &width, &height, &channelsInFile, 4), stbi_image_free};
    if (!pixels) {
        throw std::runtime_error("Could not load the image " + filename + ": " + stbi_failure_reason());
    }
    return std::make_shared<CanvasImage>(backend, width, height, reinterpret_cast<const Color*>(pixels.get()),
                                         cachePixels,
                                         style == ImageStyle::pixelArt ? TextureFilter::Sharp : TextureFilter::Smooth);
}

std::shared_ptr<ImageInternal> CanvasImageLoader::createImg(int width, int height, Color c, bool cachePixels)
{
    std::vector<Color> pixels(width > 0 && height > 0 ? static_cast<size_t>(width) * height : 0, c);
    return std::make_shared<CanvasImage>(backend, width, height, pixels.data(), cachePixels, TextureFilter::Sharp);
}

std::shared_ptr<ImageInternal> CanvasImageLoader::initImg(int width, int height, Color* pixels, bool cachePixels)
{
    std::unique_ptr<Color[]> owned{pixels};
    return std::make_shared<CanvasImage>(backend, width, height, pixels, cachePixels, TextureFilter::Smooth);
}

void CanvasImageLoader::saveImg(std::shared_ptr<ImageInternal> img, std::string filename)
{
    if (!img || !img->getPixels()) {
        throw std::runtime_error("To save an image, create it with cachePixels set to true");
    }
    int bytesPerRow = img->width() * static_cast<int>(sizeof(Color));
    if (!stbi_write_png(filename.c_str(), img->width(), img->height(), 4, img->getPixels(), bytesPerRow)) {
        throw std::runtime_error("Could not save the image " + filename);
    }
}

} // namespace mssm
