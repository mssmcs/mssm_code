#ifndef IMAGE_H
#define IMAGE_H

#include "brightpixel.h"
#include "color.h"
#include "loading.h"
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace mssm {

    // How an image looks when it is drawn larger than it is
    enum class ImageStyle {
        smooth,  // colors blend from one pixel to the next
        pixelArt // each pixel stays a sharp square
    };

    class ImageInternal
    {
    protected:
        int w;
        int h;
        Color* pixels{nullptr};
    public:
        virtual ~ImageInternal() {}
        constexpr int width() const { return w; };
        constexpr int height() const { return h; };
        virtual uint32_t textureIndex() const = 0;
        // Whether no pixel is see-through. false if that isn't known.
        virtual bool isOpaque() const { return false; }
        // For an image from ImageLoader::createEmptyImg. The pixels are those of the rows, one row
        // after the other.
        virtual void fillRows(int /*firstRow*/, int /*numRows*/, const Color* /*pixels*/)
        {
            throw std::logic_error("This graphics back end can't load an image in pieces");
        }
        // For one of PictureData::brightCopies. 0 is the whole picture.
        virtual void fillBrightRows(int /*copy*/, int /*firstRow*/, int /*numRows*/, const BrightPixel* /*pixels*/)
        {
            throw std::logic_error("This image can't be brighter than white");
        }
        Color* getPixels() {
            return pixels;
        }
    private:
//        virtual void freeCachedPixels() = 0;
        virtual void updatePixels() = 0;
        void setPixel(int x, int y, Color c) {
            pixels[y*w+x] = c;
        }
        Color getPixel(int x, int y) {
            return pixels[y*w+x];
        }
        friend class Image;
        friend class Graphics;
    };

    class Image;

    class ImageLoader
    {
    public:
        virtual ~ImageLoader() = default;

        virtual std::shared_ptr<ImageInternal> loadImg(std::string filename, bool cachePixels, ImageStyle style) = 0;
        virtual std::shared_ptr<ImageInternal> createImg(int width, int height, mssm::Color c, bool cachePixels) = 0;
        // Takes ownership of the pixels, which have to come from new[]
        virtual std::shared_ptr<ImageInternal> initImg(int width, int height, Color* pixels, bool cachePixels) = 0;
        // Copies the pixels. A back end without this makes a sharp or smooth image, whatever the style.
        virtual std::shared_ptr<ImageInternal> copyImg(int width, int height, const Color* pixels, bool cachePixels, ImageStyle style);
        virtual void saveImg(std::shared_ptr<ImageInternal> img, std::string filename) = 0;

        // For loading while the program keeps drawing. A back end without these can still load
        // everything, but then startLoading doesn't return until it's done.

        virtual std::shared_ptr<BackgroundLoader> background() { return nullptr; }

        // Makes an image that ImageInternal::fillRows has to fill before it's drawn
        virtual std::shared_ptr<ImageInternal> createEmptyImg(int /*width*/, int /*height*/, bool /*isOpaque*/, bool /*cachePixels*/, ImageStyle /*style*/)
        {
            throw std::logic_error("This graphics back end can't load an image in pieces");
        }

        // Image::startLoading uses this. The result is a copy of the image, with the file's picture.
        virtual Loading<Image> startLoadingImg(const Image& image, std::string filename, bool cachePixels, ImageStyle style);

        // How many files aren't loaded yet, of those that the program used startLoading for
        int numLoading()
        {
            auto loader = background();
            return loader ? loader->numLoading() : 0;
        }
    };

    // Copies share the picture. It is freed after the last copy is gone, or together with the window.
    class Image
    {
    protected:
        ImageLoader& imageLoader;
    public: // TODO: hack
        std::shared_ptr<ImageInternal> img;
    public:
        Image(const Image& other);
        Image(ImageLoader& imageLoader);
        Image(ImageLoader& imageLoader, const std::string &filename, bool cachePixels = false, ImageStyle style = ImageStyle::smooth);
        Image(ImageLoader& imageLoader, const std::string &filename, ImageStyle style);
        Image(ImageLoader& imageLoader, int width, int height, mssm::Color c, bool cachePixels = false);
        // From your own pixels, one row after the other
        Image(ImageLoader& imageLoader, int width, int height, const std::vector<Color>& pixels, bool cachePixels = false, ImageStyle style = ImageStyle::smooth);

        // Loads the file while the program keeps drawing. See Loading.
        static Loading<Image> startLoading(ImageLoader& imageLoader, const std::string& filename, bool cachePixels = false, ImageStyle style = ImageStyle::smooth);
        static Loading<Image> startLoading(ImageLoader& imageLoader, const std::string& filename, ImageStyle style);

        void set(int width, int height, mssm::Color c, bool cachePixels = false);
        void load(const std::string& fileName, bool cachePixels = false, ImageStyle style = ImageStyle::smooth);
        void save(const std::string& pngFileName);
        Color* pixels() { return img->pixels; } // changes won't take effect until updatePixels
        void  setPixel(int x, int y, Color c) { img->setPixel(x, y, c); } // won't take effect until updatePixels
        Color getPixel(int x, int y)          { return img->getPixel(x, y); }
        void updatePixels() { img->updatePixels(); }
        int width() const { return img->width(); }
        int height() const { return img->height(); }
        uint32_t textureIndex() const { return img->textureIndex(); }
        Image& operator=(const mssm::Image& other);
    };

}

#endif // IMAGE_H
