#include "picturefile.h"

#include "stb_image.h"

#include <algorithm>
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

} // namespace mssm
