#include "picturefile.h"

#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <stdexcept>

namespace mssm {

namespace {

PictureData toPicture(int width, int height, stbi_uc* bytes)
{
    static_assert(sizeof(Color) == 4, "stb_image gives 4 bytes per pixel");
    PictureData picture{width, height};
    picture.pixels.reset(reinterpret_cast<Color*>(bytes));
    const Color* pixels = picture.pixels.get();
    picture.isOpaque = std::all_of(pixels, pixels + static_cast<size_t>(width) * height, [](const Color& c) { return c.a == 255; });
    return picture;
}

// Makes each pixel the average of up to four. They stay in the same memory, which works because
// each one is written after it's read.
void halve(float* values, int& width, int& height)
{
    const int newWidth = std::max(width / 2, 1);
    const int newHeight = std::max(height / 2, 1);
    for (int y = 0; y < newHeight; y++) {
        const float* above = values + static_cast<size_t>(2 * y) * width * 3;
        const float* below = height > 1 ? above + static_cast<size_t>(width) * 3 : above;
        for (int x = 0; x < newWidth; x++) {
            const int left = 2 * x * 3;
            const int right = width > 1 ? left + 3 : left;
            for (int part = 0; part < 3; part++) {
                float sum = above[left + part] + above[right + part] + below[left + part] + below[right + part];
                values[(static_cast<size_t>(y) * newWidth + x) * 3 + part] = sum / 4;
            }
        }
    }
    width = newWidth;
    height = newHeight;
}

} // namespace

PictureData readPictureFile(const std::string& path)
{
    int      width{};
    int      height{};
    int      channelsInFile{};
    stbi_uc* bytes = stbi_load(path.c_str(), &width, &height, &channelsInFile, 4);
    if (!bytes) {
        throw std::runtime_error("Could not load the image " + path + ": " + stbi_failure_reason());
    }
    return toPicture(width, height, bytes);
}

PictureData readPicture(const void* bytes, size_t numBytes)
{
    int      width{};
    int      height{};
    int      channelsInFile{};
    stbi_uc* decoded = stbi_load_from_memory(static_cast<const stbi_uc*>(bytes), static_cast<int>(numBytes), &width, &height, &channelsInFile, 4);
    if (!decoded) {
        throw std::runtime_error(std::string("Could not read a picture: ") + stbi_failure_reason());
    }
    return toPicture(width, height, decoded);
}

PictureData readBrightPictureFile(const std::string& path)
{
    if (!stbi_is_hdr(path.c_str())) {
        return readPictureFile(path);
    }
    int  width{};
    int  height{};
    int  channelsInFile{};
    auto freeValues = [](float* values) { stbi_image_free(values); };
    std::unique_ptr<float[], decltype(freeValues)> values{stbi_loadf(path.c_str(), &width, &height, &channelsInFile, 3), freeValues};
    if (!values) {
        throw std::runtime_error("Could not load the image " + path + ": " + stbi_failure_reason());
    }

    // stbi_load does the same before it cuts off what is brighter than white
    const size_t numValues = static_cast<size_t>(width) * height * 3;
    std::transform(values.get(), values.get() + numValues, values.get(), [](float value) {
        return value > 0 ? std::min(std::pow(value, 1 / 2.2f), MaxBright) : 0;
    });

    PictureData picture{width, height, true};
    while (true) {
        auto& copy = picture.brightCopies.emplace_back(width, height);
        copy.pixels.reserve(static_cast<size_t>(width) * height);
        for (size_t i = 0; i < static_cast<size_t>(width) * height; i++) {
            const float* pixel = &values[3 * i];
            copy.pixels.push_back(toBrightPixel(pixel[0], pixel[1], pixel[2]));
        }
        if (width == 1 && height == 1) {
            return picture;
        }
        halve(values.get(), width, height);
    }
}

GrayPicture readGrayPictureFile(const std::string& path)
{
    GrayPicture picture;
    int         channelsInFile{};
    auto        freeValues = [](stbi_us* values) { stbi_image_free(values); };
    std::unique_ptr<stbi_us[], decltype(freeValues)> values{stbi_load_16(path.c_str(), &picture.width, &picture.height, &channelsInFile, 1), freeValues};
    if (!values) {
        throw std::runtime_error("Could not load the image " + path + ": " + stbi_failure_reason());
    }
    const size_t numValues = static_cast<size_t>(picture.width) * picture.height;
    picture.values.resize(numValues);
    std::transform(values.get(), values.get() + numValues, picture.values.begin(), [](stbi_us value) { return value / 65535.0f; });
    return picture;
}

} // namespace mssm
