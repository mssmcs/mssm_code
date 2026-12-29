#include "camera2d.h"

#include "image.h"

#include <algorithm>
#include <cmath>

namespace mssm {

namespace {

// The center to use along one direction, so that a view of this size stays in the world
double keepCenter(double center, double viewSize, double worldStart, double worldSize)
{
    if (viewSize >= worldSize) {
        return worldStart + worldSize / 2;
    }
    return std::clamp(center, worldStart + viewSize / 2, worldStart + worldSize - viewSize / 2);
}

} // namespace

Camera2d::Camera2d(Canvas2d& g)
    : Canvas2dWrapper{&g}, center{g.width() / 2.0, g.height() / 2.0}
{
}

void Camera2d::glideTo(Vec2d target, double seconds)
{
    // Covers the same distance in one long frame as in several short ones
    center += (target - center) * (1 - std::exp(-5 * seconds));
}

void Camera2d::keepInside(const Box& world)
{
    center.x = keepCenter(center.x, canvas->width() / zoom, world.corner.x, world.w);
    center.y = keepCenter(center.y, canvas->height() / zoom, world.corner.y, world.h);
}

Vec2d Camera2d::offset() const
{
    // Whole pixels, so that things don't jitter against each other while scrolling
    return {std::round(canvas->width() / 2.0 - center.x * zoom), std::round(canvas->height() / 2.0 - center.y * zoom)};
}

Vec2d Camera2d::toWorld(Vec2d screen) const
{
    return (screen - offset()) / zoom;
}

Vec2d Camera2d::toScreen(Vec2d world) const
{
    return world * zoom + offset();
}

Box Camera2d::view() const
{
    return {toWorld({0, 0}), canvas->width() / zoom, canvas->height() / zoom};
}

FontInfo Camera2d::zoomed(const FontInfo& font) const
{
    return FontInfo{font.getFace(), std::max(1, static_cast<int>(std::lround(font.getSize() * zoom)))};
}

std::vector<Vec2d> Camera2d::allToScreen(const std::vector<Vec2d>& points) const
{
    std::vector<Vec2d> result;
    result.reserve(points.size());
    for (auto& p : points) {
        result.push_back(toScreen(p));
    }
    return result;
}

// ------------------------------------------------------------------- shapes

void Camera2d::line(Vec2d p1, Vec2d p2, Color c)
{
    canvas->line(toScreen(p1), toScreen(p2), c);
}

void Camera2d::ellipse(Vec2d center, double w, double h, Color c, Color f)
{
    canvas->ellipse(toScreen(center), w * zoom, h * zoom, c, f);
}

void Camera2d::arc(Vec2d center, double w, double h, double a, double alen, Color c)
{
    canvas->arc(toScreen(center), w * zoom, h * zoom, a, alen, c);
}

void Camera2d::chord(Vec2d center, double w, double h, double a, double alen, Color c, Color f)
{
    canvas->chord(toScreen(center), w * zoom, h * zoom, a, alen, c, f);
}

void Camera2d::pie(Vec2d center, double w, double h, double a, double alen, Color c, Color f)
{
    canvas->pie(toScreen(center), w * zoom, h * zoom, a, alen, c, f);
}

void Camera2d::rect(Vec2d corner, double w, double h, Color c, Color f)
{
    canvas->rect(toScreen(corner), w * zoom, h * zoom, c, f);
}

void Camera2d::polygon(const std::vector<Vec2d>& points, Color c, Color f)
{
    canvas->polygon(allToScreen(points), c, f);
}

void Camera2d::polygon(std::initializer_list<Vec2d> points, Color c, Color f)
{
    canvas->polygon(allToScreen(points), c, f);
}

void Camera2d::polyline(const std::vector<Vec2d>& points, Color c)
{
    canvas->polyline(allToScreen(points), c);
}

void Camera2d::polyline(std::initializer_list<Vec2d> points, Color c)
{
    canvas->polyline(allToScreen(points), c);
}

void Camera2d::points(const std::vector<Vec2d>& points, Color c)
{
    canvas->points(allToScreen(points), c);
}

void Camera2d::points(std::initializer_list<Vec2d> points, Color c)
{
    canvas->points(allToScreen(points), c);
}

#ifdef SUPPORT_MSSM_ARRAY
void Camera2d::polygon(const Array<Vec2d>& points, Color border, Color fill)
{
    canvas->polygon(allToScreen({points.begin(), points.end()}), border, fill);
}

void Camera2d::polyline(const Array<Vec2d>& points, Color color)
{
    canvas->polyline(allToScreen({points.begin(), points.end()}), color);
}

void Camera2d::points(const Array<Vec2d>& points, Color c)
{
    canvas->points(allToScreen({points.begin(), points.end()}), c);
}
#endif

void Camera2d::polygonPattern(const std::vector<Vec2d>& points, Color c, Color f)
{
    canvas->polygonPattern(allToScreen(points), c, f);
}

void Camera2d::polygonPattern(std::initializer_list<Vec2d> points, Color c, Color f)
{
    canvas->polygonPattern(allToScreen(points), c, f);
}

void Camera2d::point(Vec2d pos, Color c)
{
    canvas->point(toScreen(pos), c);
}

// --------------------------------------------------------------------- text

void Camera2d::text(Vec2d pos, const FontInfo& sizeAndFace, const std::string& str, Color textcolor, HAlign hAlign,
                    VAlign vAlign)
{
    canvas->text(toScreen(pos), zoomed(sizeAndFace), str, textcolor, hAlign, vAlign);
}

void Camera2d::textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents)
{
    canvas->textExtents(zoomed(sizeAndFace), str, extents);
    for (float* size : {&extents.fontAscent, &extents.fontDescent, &extents.fontHeight, &extents.textHeight,
                        &extents.textWidth, &extents.textAdvance}) {
        *size = static_cast<float>(*size / zoom);
    }
}

double Camera2d::textWidth(const FontInfo& sizeAndFace, const std::string& str)
{
    return canvas->textWidth(zoomed(sizeAndFace), str) / zoom;
}

std::vector<double> Camera2d::getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text)
{
    auto offsets = canvas->getCharacterXOffsets(zoomed(sizeAndFace), toScreen({startX, 0}).x, text);
    for (double& x : offsets) {
        x = toWorld({x, 0}).x;
    }
    return offsets;
}

// ------------------------------------------------------------------- images

void Camera2d::image(Vec2d pos, const Image& img, double alpha)
{
    image(pos, img.width(), img.height(), img, alpha);
}

void Camera2d::image(Vec2d pos, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    image(pos, srcw, srch, img, src, srcw, srch, alpha);
}

void Camera2d::image(Vec2d pos, double w, double h, const Image& img, double alpha)
{
    canvas->image(toScreen(pos), w * zoom, h * zoom, img, alpha);
}

void Camera2d::image(Vec2d pos, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    canvas->image(toScreen(pos), w * zoom, h * zoom, img, src, srcw, srch, alpha);
}

void Camera2d::imageC(Vec2d center, double angle, const Image& img, double alpha)
{
    imageC(center, angle, img.width(), img.height(), img, alpha);
}

void Camera2d::imageC(Vec2d center, double angle, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    imageC(center, angle, srcw, srch, img, src, srcw, srch, alpha);
}

void Camera2d::imageC(Vec2d center, double angle, double w, double h, const Image& img, double alpha)
{
    canvas->imageC(toScreen(center), angle, w * zoom, h * zoom, img, alpha);
}

void Camera2d::imageC(Vec2d center, double angle, double w, double h, const Image& img, Vec2d src, int srcw, int srch,
                      double alpha)
{
    canvas->imageC(toScreen(center), angle, w * zoom, h * zoom, img, src, srcw, srch, alpha);
}

void Camera2d::drawEffect(Vec2d corner, double w, double h, const Effect& effect, const std::vector<Image>& images, const EffectNumbers& numbers)
{
    canvas->drawEffect(toScreen(corner), w * zoom, h * zoom, effect, images, numbers);
}

// ----------------------------------------------------------------- clipping

bool Camera2d::isClipped(Vec2d pos) const
{
    return canvas->isClipped(toScreen(pos));
}

void Camera2d::pushClip(int x, int y, int w, int h, bool replace)
{
    Vec2d corner = toScreen({x, y});
    canvas->pushClip(static_cast<int>(std::lround(corner.x)), static_cast<int>(std::lround(corner.y)),
                     static_cast<int>(std::lround(w * zoom)), static_cast<int>(std::lround(h * zoom)), replace);
}

void Camera2d::setClip(int x, int y, int w, int h)
{
    Vec2d corner = toScreen({x, y});
    canvas->setClip(static_cast<int>(std::lround(corner.x)), static_cast<int>(std::lround(corner.y)),
                    static_cast<int>(std::lround(w * zoom)), static_cast<int>(std::lround(h * zoom)));
}

} // namespace mssm
