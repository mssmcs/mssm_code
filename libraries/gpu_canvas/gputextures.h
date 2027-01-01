#ifndef GPUTEXTURES_H
#define GPUTEXTURES_H

#include <map>
#include <memory>

#include "canvasbackend.h"
#include "gpudevice.h"

namespace mssm {

// The textures that a CanvasRenderer made, with their ids
class GpuTextures {
public:
    struct Texture {
        std::unique_ptr<GpuTexture> texture;
        TextureFormat               format;
        bool                        isSharp;  // see TextureFilter
        int                         numSizes; // its own, and those of its smaller copies
    };

private:
    GpuDevice&                   gpu;
    std::map<TextureId, Texture> textures;
    TextureId                    nextId{1};
    TextureId                    white; // one white pixel, for a shader's textures that aren't used

public:
    explicit GpuTextures(GpuDevice& gpu);

    TextureId getNextId() const { return nextId; }
    void setNextId(TextureId id) { nextId = id; }

    TextureId create(int width, int height, TextureFormat format, TextureFilter filter);

    // size: 0 for the texture itself, 1 for the first smaller copy, and so on
    void update(TextureId id, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow);
    void destroy(TextureId id);

    const Texture& at(TextureId id) const { return textures.at(id); }
    TextureId getWhite() const { return white; }
    const Texture& orWhite(TextureId id) const; // the white one if there is no such texture
};

} // namespace mssm

#endif // GPUTEXTURES_H
