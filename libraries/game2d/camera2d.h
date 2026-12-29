#ifndef CAMERA2D_H
#define CAMERA2D_H

#include "canvas2d.h"
#include "shapes2d.h"

namespace mssm {

// Scrolls and zooms. Draw with a camera instead of g, using positions in the game's world,
// and it shows the part of the world around its center. Lines stay 1 pixel wide.
//
// Draw with g for things that stay in place on the screen, such as the score.
class Camera2d : public Canvas2dWrapper
{
public:
    Vec2d  center;  // the middle of the window shows this position in the world
    double zoom{1}; // 2 shows everything twice as large

    // Starts where drawing with the camera is the same as drawing with g
    explicit Camera2d(Canvas2d& g);

    void follow(Vec2d target) { center = target; }
    void glideTo(Vec2d target, double seconds); // catches up smoothly. seconds is the time since the last frame.
    void keepInside(const Box& world);          // don't show what's outside. A world smaller than the window is centered.

    Vec2d toWorld(Vec2d screen) const; // camera.toWorld(g.mousePos()) is where the mouse is in the world
    Vec2d toScreen(Vec2d world) const;
    Box   view() const;                // the part of the world in the window

    // Canvas2d interface
    using Canvas2dWrapper::polygon;
    using Canvas2dWrapper::polyline;
    using Canvas2dWrapper::points;
    void line(Vec2d p1, Vec2d p2, Color c = WHITE) override;
    void ellipse(Vec2d center, double w, double h, Color c = WHITE, Color f = TRANSPARENT) override;
    void arc(Vec2d center, double w, double h, double a, double alen, Color c = WHITE) override;
    void chord(Vec2d center, double w, double h, double a, double alen, Color c = WHITE, Color f = TRANSPARENT) override;
    void pie(Vec2d center, double w, double h, double a, double alen, Color c = WHITE, Color f = TRANSPARENT) override;
    void rect(Vec2d corner, double w, double h, Color c = WHITE, Color f = TRANSPARENT) override;
    void polygon(const std::vector<Vec2d>& points, Color c = WHITE, Color f = TRANSPARENT) override;
    void polygon(std::initializer_list<Vec2d> points, Color c = WHITE, Color f = TRANSPARENT) override;
    void polyline(const std::vector<Vec2d>& points, Color c = WHITE) override;
    void polyline(std::initializer_list<Vec2d> points, Color c = WHITE) override;
    void points(const std::vector<Vec2d>& points, Color c = WHITE) override;
    void points(std::initializer_list<Vec2d> points, Color c = WHITE) override;
#ifdef SUPPORT_MSSM_ARRAY
    void polygon(const Array<Vec2d>& points, Color border, Color fill = TRANSPARENT) override;
    void polyline(const Array<Vec2d>& points, Color color) override;
    void points(const Array<Vec2d>& points, Color c) override;
#endif
    void polygonPattern(const std::vector<Vec2d>& points, Color c = WHITE, Color f = TRANSPARENT) override;
    void polygonPattern(std::initializer_list<Vec2d> points, Color c = WHITE, Color f = TRANSPARENT) override;
    void point(Vec2d pos, Color c) override;

    // Sizes and widths of text are in the world too
    void text(Vec2d pos, const FontInfo& sizeAndFace, const std::string& str, Color textcolor = WHITE,
              HAlign hAlign = HAlign::left, VAlign vAlign = VAlign::baseline) override;
    void textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents) override;
    double textWidth(const FontInfo& sizeAndFace, const std::string& str) override;
    std::vector<double> getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text) override;

    void image(Vec2d pos, const Image& img, double alpha = 1.0) override;
    void image(Vec2d pos, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void image(Vec2d pos, double w, double h, const Image& img, double alpha = 1.0) override;
    void image(Vec2d pos, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, const Image& img, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, double w, double h, const Image& img, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, double w, double h, const Image& img, Vec2d src, int srcw, int srch,
                double alpha = 1.0) override;

    void drawEffect(Vec2d corner, double w, double h, const Effect& effect, const std::vector<Image>& images, const EffectNumbers& numbers) override;

    bool isClipped(Vec2d pos) const override;
    void pushClip(int x, int y, int w, int h, bool replace) override;
    void setClip(int x, int y, int w, int h) override;

private:
    Vec2d offset() const; // where the world's {0, 0} is on the screen
    FontInfo zoomed(const FontInfo& font) const;
    std::vector<Vec2d> allToScreen(const std::vector<Vec2d>& points) const;
};

} // namespace mssm

#endif // CAMERA2D_H
