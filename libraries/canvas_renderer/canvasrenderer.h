#ifndef CANVASRENDERER_H
#define CANVASRENDERER_H

#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "canvas2d.h"
#include "canvasbackend.h"
#include "image.h"
#include "textrenderer.h"

namespace mssm {

// A Canvas2d for any graphics back end that implements CanvasBackend.
//
// It turns every shape into triangles and collects them, then gives the back end the
// whole frame at once. Neighboring shapes share one draw where they can, which is much
// faster than drawing them one at a time.
//
// Lines are 1 unit wide and cover whole pixels when their coordinates are whole numbers.
class CanvasRenderer : public Canvas2d {
private:
    CanvasBackend& backend;
    CanvasFrame    frame;
    TextureId      fontAtlas{NoTexture};
    TextRenderer   textRenderer;

    CanvasRect              clip;      // the one in use now
    std::vector<CanvasRect> clipStack;
    CanvasRect              viewport;

    // Images drawn in this frame, so they stay alive until the back end has drawn them
    std::vector<std::shared_ptr<ImageInternal>> imagesInUse;

    CanvasRect fullCanvas() const { return {0, 0, frame.width, frame.height}; }

    // Call startTriangles, then addVertex three times per triangle.
    // startTriangles returns false if everything is clipped, so there is nothing to add.
    bool startTriangles(TextureId texture);
    void addVertex(Vec2d pos, Color c, Vec2d uv = {0, 0});
    void addQuad(Vec2d a, Vec2d b, Vec2d c, Vec2d d, Color color);

    void fillPolygon(std::span<const Vec2d> points, Color c);
    void strokePath(std::span<const Vec2d> points, bool closed, Color c);

    // Points along an ellipse. Angles are in radians and go counterclockwise.
    static std::vector<Vec2d> arcPoints(Vec2d center, double w, double h, double a, double alen);

    void drawImage(Vec2d center, double angle, double w, double h, const Image& img,
                   Vec2d src, double srcw, double srch, double alpha);

public:
    // The back end must outlive the canvas
    explicit CanvasRenderer(CanvasBackend& backend);
    ~CanvasRenderer();

    CanvasRenderer(const CanvasRenderer&) = delete;
    CanvasRenderer& operator=(const CanvasRenderer&) = delete;

    // Call these around each frame. The size is the window's size in its own units,
    // which are the units that mouse positions use.
    void beginFrame(int width, int height);
    void endFrame();

    // Canvas2d interface
    bool isDrawable() override { return frame.width > 0 && frame.height > 0; }
    int  width() override { return frame.width; }
    int  height() override { return frame.height; }
    void setBackground(Color c) override { frame.background = c; }

    void line(Vec2d p1, Vec2d p2, Color c = WHITE) override;
    void ellipse(Vec2d center, double w, double h, Color c = WHITE, Color f = TRANSPARENT) override;
    void arc(Vec2d center, double w, double h, double a, double alen, Color c = WHITE) override;
    void chord(Vec2d center, double w, double h, double a, double alen, Color c = WHITE, Color f = TRANSPARENT) override;
    void pie(Vec2d center, double w, double h, double a, double alen, Color c = WHITE, Color f = TRANSPARENT) override;
    void rect(Vec2d corner, double w, double h, Color c = WHITE, Color f = TRANSPARENT) override;

    // The fill is only right for polygons that don't cross themselves
    void polygon(const std::vector<Vec2d>& points, Color border, Color fill = TRANSPARENT) override;
    void polygon(std::initializer_list<Vec2d> points, Color border, Color fill = TRANSPARENT) override;
    void polyline(const std::vector<Vec2d>& points, Color color) override;
    void polyline(std::initializer_list<Vec2d> points, Color color) override;
    void point(Vec2d pos, Color c) override;
    void points(const std::vector<Vec2d>& points, Color c) override;
    void points(std::initializer_list<Vec2d> points, Color c) override;

    void text(Vec2d pos, const FontInfo& sizeAndFace, const std::string& str, Color textcolor = WHITE,
              HAlign hAlign = HAlign::left, VAlign vAlign = VAlign::baseline) override;
    void textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents) override;
    double textWidth(const FontInfo& sizeAndFace, const std::string& str) override;
    std::vector<double> getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text) override;

    // An image's textureIndex() must be the back end's TextureId for it
    void image(Vec2d pos, const Image& img, double alpha = 1.0) override;
    void image(Vec2d pos, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void image(Vec2d pos, double w, double h, const Image& img, double alpha = 1.0) override;
    void image(Vec2d pos, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, const Image& img, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, double w, double h, const Image& img, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;

    bool isClipped(Vec2d pos) const override;
    void pushClip(int x, int y, int w, int h, bool replace) override;
    void popClip() override;
    void setClip(int x, int y, int w, int h) override;
    void resetClip() override;

    // Squeezes the whole canvas into a rectangle
    void setViewport(int x, int y, int w, int h) override;
    void resetViewport() override;

    void pushGroup(std::string /*groupName*/) override {}
    void popGroup() override {}
    void polygonPattern(const std::vector<Vec2d>& points, Color c = WHITE, Color f = TRANSPARENT) override { polygon(points, c, f); }
    void polygonPattern(std::initializer_list<Vec2d> points, Color c = WHITE, Color f = TRANSPARENT) override { polygon(points, c, f); }
};

} // namespace mssm

#endif // CANVASRENDERER_H
