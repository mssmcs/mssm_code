#include "image.h"

using namespace std;
using namespace mssm;

namespace {

// For back ends that can't load in the background
class LoadingWholeImage : public LoadingJobOf<Image>
{
    Image      image;
    string     filename;
    bool       cachePixels;
    ImageStyle style;
public:
    LoadingWholeImage(const Image& image, string filename, bool cachePixels, ImageStyle style)
        : image{image}, filename{std::move(filename)}, cachePixels{cachePixels}, style{style}
    {
    }

protected:
    void read() override {}
    bool send(int64_t& /*bytesLeft*/) override
    {
        image.load(filename, cachePixels, style);
        result.emplace(image);
        return true;
    }
};

} // namespace

Loading<Image> ImageLoader::startLoadingImg(const Image& image, std::string filename, bool cachePixels, ImageStyle style)
{
    return {make_shared<LoadingWholeImage>(image, std::move(filename), cachePixels, style), nullptr};
}


Image::Image(const Image &other)
    : imageLoader{other.imageLoader}, img{other.img}
{
}

Image::Image(ImageLoader& imageLoader)
    : imageLoader(imageLoader)
{
}

Image::Image(ImageLoader& imageLoader, const std::string &filename, bool cachePixels, ImageStyle style)
    : imageLoader(imageLoader)
{
    load(filename, cachePixels, style);
}

Image::Image(ImageLoader& imageLoader, const std::string &filename, ImageStyle style)
    : Image(imageLoader, filename, false, style)
{
}

Image::Image(ImageLoader& imageLoader, int width, int height, mssm::Color c, bool cachePixels)
    : imageLoader(imageLoader)
{
    set(width, height, c, cachePixels);
}

Loading<Image> Image::startLoading(ImageLoader& imageLoader, const std::string& filename, bool cachePixels, ImageStyle style)
{
    return imageLoader.startLoadingImg(Image(imageLoader), filename, cachePixels, style);
}

Loading<Image> Image::startLoading(ImageLoader& imageLoader, const std::string& filename, ImageStyle style)
{
    return startLoading(imageLoader, filename, false, style);
}

void Image::set(int width, int height, mssm::Color c, bool cachePixels)
{
    img = imageLoader.createImg(width, height, c, cachePixels);
}

void Image::load(const std::string& filename, bool cachePixels, ImageStyle style)
{
    img = imageLoader.loadImg(filename, cachePixels, style);
}

void Image::save(const std::string& pngFileName)
{
    imageLoader.saveImg(img, pngFileName);
}

Image &Image::operator=(const Image &other)
{
    img = other.img;
    return *this;
}
