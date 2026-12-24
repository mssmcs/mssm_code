#ifndef CANVASBACKEND_H
#define CANVASBACKEND_H

#include <cstdint>
#include <vector>

#include "color.h"

namespace mssm {

using TextureId = uint32_t;
constexpr TextureId NoTexture = 0;

enum class TextureFormat {
    Alpha, // 1 byte per pixel: how opaque it is. The color comes from the vertices.
    RGBA   // 4 bytes per pixel, the same layout as mssm::Color
};

// How a texture looks when it is drawn larger than it is
enum class TextureFilter {
    Smooth, // colors blend from one pixel to the next
    Sharp   // each pixel is a square of one color
};

// Positions are in the canvas's units, with 0, 0 at the top left.
// u and v go from 0, 0 at the texture's top left to 1, 1 at its bottom right.
struct CanvasVertex {
    float x, y;
    float u, v;
    Color color;
};

struct CanvasRect {
    int x{0}, y{0}, width{0}, height{0};
    bool operator==(const CanvasRect&) const = default;
};

// A run of triangles (3 vertices each) that share a texture and clip rectangle
struct CanvasDraw {
    TextureId  texture{NoTexture};
    CanvasRect clip;           // always inside the canvas, and never empty
    uint32_t   firstVertex{0}; // index into CanvasFrame::vertices
    uint32_t   vertexCount{0};
};

// Everything there is to draw in one frame
struct CanvasFrame {
    int   width{0};
    int   height{0};
    Color background;
    std::vector<CanvasVertex> vertices;
    std::vector<CanvasDraw>   draws; // in order, from back to front
};

// What a graphics back end (WebGPU, Metal, ...) implements to get a full Canvas2d.
// CanvasRenderer does the rest.
class CanvasBackend {
public:
    virtual ~CanvasBackend() = default;

    // Returns a new texture's id, which must not be NoTexture. Its contents don't matter yet.
    virtual TextureId createTexture(int width, int height, TextureFormat format, TextureFilter filter) = 0;

    // Copies a rectangle of pixels to the texture. pixels points to the rectangle's first
    // pixel, and each row starts bytesPerRow after the one before.
    virtual void updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow) = 0;

    virtual void destroyTexture(TextureId texture) = 0;

    // Fills the window with the background color, then draws the frame. On a high resolution
    // screen the window can have more pixels than the canvas, so scale the positions and
    // clip rectangles to fit.
    //
    // Each pixel's color is the vertex color times the texture's color, blended over what is
    // already there using its alpha (which is not premultiplied).
    virtual void draw(const CanvasFrame& frame) = 0;
};

} // namespace mssm

#endif // CANVASBACKEND_H
