#include "canvasimageloader.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "picturefile.h"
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
    // Without contents, until fillRows is called for all of it
    CanvasImage(CanvasBackend& backend, int width, int height, bool isOpaque, bool cachePixels, TextureFilter filter)
        : weakBackend{backend.weak()}, opaque{isOpaque}
    {
        if (width <= 0 || height <= 0) {
            throw std::runtime_error("An image's width and height must be more than 0");
        }
        w = width;
        h = height;
        texture = backend.createTexture(width, height, TextureFormat::RGBA, filter);
        if (cachePixels) {
            cached.resize(static_cast<size_t>(width) * height);
            pixels = cached.data();
        }
    }
    CanvasImage(CanvasBackend& backend, int width, int height, const Color* newPixels, bool cachePixels, TextureFilter filter)
        : CanvasImage(backend, width, height, false, cachePixels, filter)
    {
        upload(newPixels);
        std::copy_n(newPixels, cached.size(), cached.begin());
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

    void fillRows(int firstRow, int numRows, const Color* newPixels) override
    {
        if (auto backend = weakBackend.lock()) {
            backend->updateTexture(texture, {0, firstRow, w, numRows}, newPixels, w * static_cast<int>(sizeof(Color)));
        }
        if (pixels) {
            std::copy_n(newPixels, static_cast<size_t>(w) * numRows, pixels + static_cast<size_t>(w) * firstRow);
        }
    }
};

class LoadingImage : public LoadingJobOf<Image>
{
private:
    CanvasImageLoader&           loader;
    Image                        image;
    std::string                  filename;
    bool                         cachePixels;
    ImageStyle                   style;
    PictureData                  picture;
    std::optional<PictureSender> sender;

    void read() override { picture = readPictureFile(filename); }

    bool send(int64_t& bytesLeft) override
    {
        if (!sender) {
            image.img = loader.createEmptyImg(picture.width, picture.height, picture.isOpaque, cachePixels, style);
            sender.emplace(std::move(picture), image.img);
        }
        if (!sender->send(bytesLeft)) {
            return false;
        }
        result.emplace(image);
        return true;
    }

public:
    LoadingImage(CanvasImageLoader& loader, const Image& image, std::string filename, bool cachePixels, ImageStyle style)
        : loader{loader}, image{image}, filename{std::move(filename)}, cachePixels{cachePixels}, style{style}
    {
    }
};

} // namespace

std::shared_ptr<ImageInternal> CanvasImageLoader::loadImg(std::string filename, bool cachePixels, ImageStyle style)
{
    PictureData picture = readPictureFile(filename);
    auto        image = createEmptyImg(picture.width, picture.height, picture.isOpaque, cachePixels, style);
    image->fillRows(0, picture.height, picture.pixels.get());
    return image;
}

std::shared_ptr<ImageInternal> CanvasImageLoader::createEmptyImg(int width, int height, bool isOpaque, bool cachePixels, ImageStyle style)
{
    return std::make_shared<CanvasImage>(backend, width, height, isOpaque, cachePixels,
                                         style == ImageStyle::pixelArt ? TextureFilter::Sharp : TextureFilter::Smooth);
}

Loading<Image> CanvasImageLoader::startLoadingImg(const Image& image, std::string filename, bool cachePixels, ImageStyle style)
{
    return {std::make_shared<LoadingImage>(*this, image, std::move(filename), cachePixels, style), loader};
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

std::shared_ptr<ImageInternal> CanvasImageLoader::copyImg(int width, int height, const Color* pixels, bool cachePixels, ImageStyle style)
{
    return std::make_shared<CanvasImage>(backend, width, height, pixels, cachePixels,
                                         style == ImageStyle::pixelArt ? TextureFilter::Sharp : TextureFilter::Smooth);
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
