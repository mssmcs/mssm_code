#include "textrenderer.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <utility>

#include "fontstash.h"

TextRenderer::TextRenderer(UpdateAtlas updateAtlas, DrawTriangles drawTriangles)
    : updateAtlas{std::move(updateAtlas)}, drawTriangles{std::move(drawTriangles)}
{
    FONSparams params{};
    params.width = AtlasSize;
    params.height = AtlasSize;
    params.flags = FONS_ZERO_TOPLEFT;
    params.userPtr = this;
    params.renderUpdate = renderUpdate;
    params.renderDraw = renderDraw;

    fs = fonsCreateInternal(&params);
    if (!fs) {
        throw std::runtime_error("Could not set up text drawing");
    }
    fonsSetErrorCallback(fs, handleError, this);

    fonts.load([this](const std::string& name, const std::string& path) {
        return fonsAddFont(fs, name.c_str(), path.c_str(), 0);
    });
}

TextRenderer::~TextRenderer()
{
    fonsDeleteInternal(fs);
}

void TextRenderer::selectFont(const FontInfo& sizeAndFace)
{
    fonsClearState(fs);
    fonsSetSize(fs, static_cast<float>(sizeAndFace.getSize()));
    fonsSetFont(fs, fonts.id(sizeAndFace));
}

void TextRenderer::draw(double x, double y, const FontInfo& sizeAndFace, const std::string& str,
                        mssm::Color textColor, HAlign hAlign, VAlign vAlign)
{
    selectFont(sizeAndFace);
    fonsSetAlign(fs, static_cast<int>(hAlign) | static_cast<int>(vAlign));
    color = textColor;
    fonsDrawText(fs, static_cast<float>(x), static_cast<float>(y), str.c_str(), str.c_str() + str.length());
}

void TextRenderer::textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents)
{
    extents = {};
    float bounds[4]{}; // xmin, ymin, xmax, ymax

    selectFont(sizeAndFace);
    extents.textAdvance = fonsTextBounds(fs, 0, 0, str.c_str(), str.c_str() + str.length(), bounds);
    fonsLineBounds(fs, 0, &bounds[1], &bounds[3]); // use the line height for the height, as NanoVG does
    extents.textWidth = bounds[2] - bounds[0];
    extents.textHeight = bounds[3] - bounds[1];
    fonsVertMetrics(fs, &extents.fontAscent, &extents.fontDescent, &extents.fontHeight);
}

double TextRenderer::textWidth(const FontInfo& sizeAndFace, const std::string& str)
{
    TextExtents extents;
    textExtents(sizeAndFace, str, extents);
    return extents.textWidth;
}

std::vector<double> TextRenderer::getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text)
{
    std::vector<double> xOffsets;
    double end = startX;

    selectFont(sizeAndFace);

    FONStextIter iter{};
    FONSquad quad{};
    if (fonsTextIterInit(fs, &iter, static_cast<float>(startX), 0, text.c_str(), text.c_str() + text.length(),
                         FONS_GLYPH_BITMAP_OPTIONAL)) {
        while (fonsTextIterNext(fs, &iter, &quad)) {
            xOffsets.push_back(iter.x);
            end = std::max(iter.nextx, quad.x1);
        }
    }
    xOffsets.push_back(end);
    return xOffsets;
}

void TextRenderer::renderUpdate(void* uptr, int* rect, const unsigned char* data)
{
    // rect is xmin, ymin, xmax, ymax
    static_cast<TextRenderer*>(uptr)->updateAtlas(rect[0], rect[1], rect[2] - rect[0], rect[3] - rect[1], data);
}

void TextRenderer::renderDraw(void* uptr, const float* verts, const float* tcoords, const unsigned int*, int nverts)
{
    // The color array is ignored: each draw() has one color, and fontstash flushes at the end of it
    auto* self = static_cast<TextRenderer*>(uptr);
    self->drawTriangles(verts, tcoords, nverts, self->color);
}

void TextRenderer::handleError(void* uptr, int error, int val)
{
    auto* self = static_cast<TextRenderer*>(uptr);
    if (error == FONS_ATLAS_FULL) {
        // Start the atlas again with only the glyphs that are still in use. Text already
        // drawn in this frame can look wrong until the next one.
        fonsResetAtlas(self->fs, AtlasSize, AtlasSize);
    }
    else if (error == FONS_SCRATCH_FULL) {
        printf("Text is too large to draw (needed %d bytes for a character).\n", val);
    }
}
