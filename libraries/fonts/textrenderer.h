#ifndef TEXTRENDERER_H
#define TEXTRENDERER_H

#include <functional>
#include <string>
#include <vector>

#include "color.h"
#include "fontset.h"
#include "textinfo.h"

typedef struct FONScontext FONScontext;

// Draws and measures text for a graphics back end that has no text code of its own.
// It turns text into textured triangles and keeps the glyphs in one square texture
// (the atlas), so text has the same size and layout on every back end.
//
// To use it, a back end:
//   1. creates an AtlasSize x AtlasSize texture with one 8 bit channel
//   2. passes a function that copies part of the atlas to that texture
//   3. passes a function that draws triangles, using the texture as the color's alpha
class TextRenderer
{
public:
    static constexpr int AtlasSize = 2048;

    // Copy the rectangle at x, y to the texture. atlas is the whole atlas:
    // AtlasSize rows of AtlasSize bytes.
    using UpdateAtlas = std::function<void(int x, int y, int width, int height, const unsigned char* atlas)>;

    // Draw a list of triangles. positions and texCoords each hold an x, y pair per vertex.
    using DrawTriangles = std::function<void(const float* positions, const float* texCoords, int numVertices, mssm::Color color)>;

    // Loads the shared fonts
    TextRenderer(UpdateAtlas updateAtlas, DrawTriangles drawTriangles);
    ~TextRenderer();

    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    void draw(double x,
              double y,
              const FontInfo& sizeAndFace,
              const std::string& str,
              mssm::Color textColor = mssm::WHITE,
              HAlign hAlign = HAlign::left,
              VAlign vAlign = VAlign::baseline);

    // These give zeros if no font loaded
    void   textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents);
    double textWidth(const FontInfo& sizeAndFace, const std::string& str);

    // The x position of each character, then the position after the last one
    std::vector<double> getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text);

private:
    UpdateAtlas updateAtlas;
    DrawTriangles drawTriangles;
    FONScontext* fs{nullptr};
    FontSet fonts;
    mssm::Color color;

    void selectFont(const FontInfo& sizeAndFace);

    static void renderUpdate(void* uptr, int* rect, const unsigned char* data);
    static void renderDraw(void* uptr, const float* verts, const float* tcoords, const unsigned int* colors, int nverts);
    static void handleError(void* uptr, int error, int val);
};

#endif // TEXTRENDERER_H
