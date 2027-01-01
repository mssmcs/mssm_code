#include "gputextures.h"

#include <utility>

namespace mssm {

GpuTextures::GpuTextures(GpuDevice& gpu) : gpu{gpu}, white{create(1, 1, TextureFormat::RGBA, TextureFilter::Sharp)}
{
    update(white, 0, {0, 0, 1, 1}, &WHITE, sizeof(Color));
}

TextureId GpuTextures::create(int width, int height, TextureFormat format, TextureFilter filter)
{
    GpuTextureInfo info{.width = width, .height = height, .format = GpuFormat::RGBA8};
    switch (format) {
    case TextureFormat::Alpha: info.format = GpuFormat::R8; break;
    case TextureFormat::RGBA: info.use = GpuTextureInfo::Use::ReadAndDraw; break; // for the smaller copies
    case TextureFormat::Bright: info.format = GpuFormat::RGB9E5; break;
    }
    if (format != TextureFormat::Alpha) {
        info.numSizes = static_cast<int>(numTextureSizes(static_cast<uint32_t>(width), static_cast<uint32_t>(height)));
    }
    textures.emplace(nextId, Texture{gpu.createTexture(info), format, filter == TextureFilter::Sharp, info.numSizes});
    return nextId++;
}

void GpuTextures::update(TextureId id, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    gpu.writeTexture(*textures.at(id).texture, size, rect, pixels, bytesPerRow);
}

void GpuTextures::destroy(TextureId id)
{
    textures.erase(id);
}

const GpuTextures::Texture& GpuTextures::orWhite(TextureId id) const
{
    auto found = textures.find(id);
    return found == textures.end() ? textures.at(white) : found->second;
}

} // namespace mssm
