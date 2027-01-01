#include "canvasrenderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <list>
#include <numbers>
#include <stdexcept>

#include "polypartition.h"

namespace mssm {

namespace {

constexpr double HalfLine = 0.5;

// Moves a line from the corner between pixels to the middle of a pixel,
// so it covers one row of pixels instead of half of two rows
constexpr Vec2d PixelCenter{0.5, 0.5};

// Copies the points, leaving out any that repeat the one before
std::vector<Vec2d> withoutRepeats(std::span<const Vec2d> points, bool closed)
{
    std::vector<Vec2d> result;
    result.reserve(points.size());
    for (auto& p : points) {
        if (result.empty() || p.x != result.back().x || p.y != result.back().y) {
            result.push_back(p);
        }
    }
    while (closed && result.size() > 1 && result.front().x == result.back().x && result.front().y == result.back().y) {
        result.pop_back();
    }
    return result;
}

// Whether every corner turns the same way, and the points only go around once.
// The points must not repeat the one before.
bool isConvex(std::span<const Vec2d> points)
{
    bool   turnsLeft = false;
    bool   turnsRight = false;
    int    numFlips = 0; // how often the direction changes between left and right
    double lastX = 0;
    for (size_t i = 0; i < points.size(); i++) {
        Vec2d corner = points[(i + 1) % points.size()];
        Vec2d in = corner - points[i];
        Vec2d out = points[(i + 2) % points.size()] - corner;
        double turn = in.x * out.y - in.y * out.x;
        turnsLeft = turnsLeft || turn < 0;
        turnsRight = turnsRight || turn > 0;
        if (turn == 0 && in.x * out.x + in.y * out.y < 0) {
            return false; // goes straight back
        }
        if (in.x != 0) {
            numFlips += in.x * lastX < 0 ? 1 : 0;
            lastX = in.x;
        }
    }
    // A star that crosses itself also turns only one way, but goes around more than once.
    // Going around once flips twice, and one of those can be between the last side and the first.
    return turnsLeft != turnsRight && numFlips <= 2;
}

class RendererEffect : public EffectInternal
{
    std::weak_ptr<CanvasBackend> weakBackend;
    CanvasEffect                 effect;
public:
    RendererEffect(CanvasBackend& backend, const CanvasEffect& effect) : weakBackend{backend.weak()}, effect{effect} {}
    ~RendererEffect() override
    {
        if (auto backend = weakBackend.lock()) {
            backend->destroyEffect(effect.id);
        }
    }
    RendererEffect(const RendererEffect&) = delete;
    RendererEffect& operator=(const RendererEffect&) = delete;

    uint32_t effectIndex() const override { return effect.id; }
    int      numImages() const override { return effect.numImages; }
};

std::vector<Vec2d> shifted(std::span<const Vec2d> points)
{
    std::vector<Vec2d> result(points.begin(), points.end());
    for (auto& p : result) {
        p = p + PixelCenter;
    }
    return result;
}

} // namespace

CanvasRenderer::CanvasRenderer(CanvasBackend& backend)
    : backend{backend},
      fontAtlas{backend.createTexture(TextRenderer::AtlasSize, TextRenderer::AtlasSize, TextureFormat::Alpha, TextureFilter::Smooth)},
      textRenderer{
          [this](int x, int y, int width, int height, const unsigned char* atlas) {
              this->backend.updateTexture(fontAtlas, {x, y, width, height},
                                          atlas + y * TextRenderer::AtlasSize + x, TextRenderer::AtlasSize);
          },
          [this](const float* positions, const float* texCoords, int numVertices, Color color) {
              if (startTriangles(CanvasKind::Text, fontAtlas)) {
                  for (int i = 0; i < numVertices * 2; i += 2) {
                      addVertex(Vec2d{positions[i], positions[i + 1]}, color, Vec2d{texCoords[i], texCoords[i + 1]});
                  }
              }
          }}
{
    mat4x4_identity(modelMatrix);
}

CanvasRenderer::~CanvasRenderer()
{
    backend.destroyTexture(fontAtlas);
}

void CanvasRenderer::beginFrame(int width, int height, double seconds)
{
    moveWind(seconds);
    frame.width = width;
    frame.height = height;
    frame.vertices.clear();
    frame.ellipses.clear();
    frame.draws.clear();
    frame.effectNumbers.clear();
    forgetUnusedTextures();
    frame.vertices3d.clear();
    frame.bones.clear();
    frame.instances.clear();
    frame.draws3d.clear();
    for (auto& last : lastDraws) {
        last.clear();
    }
    drawsCast.clear();
    drawBoxes.clear();
    bentBoxes.clear();
    frame.lights.clear();
    skyDraws.clear();
    frame.glow = 0;
    frame.hasBrightHalos = false;
    frame.shadows.distance = 0;
    frame.occlusion.distance = 0;
    frame.shadows.casters.clear();
    hiddenCasters.clear();
    hiddenCasterOf.clear();
    instanceDraws.clear();
    instancesAreSorted = true;
    firstOpenDraw3d = 0;
    imagesInUse.clear();
    effectsInUse.clear();
    meshesInUse.clear();
    clipStack.clear();
    resetClip();
    resetViewport();
    resetModelMatrix();
}

void CanvasRenderer::endFrame()
{
    drawDetailMarkers();
    sortInstances();
    collectCasters();
    removeHiddenLights();
    insertSkies();
    scaleHalos();
    backend.draw(frame);
    imagesInUse.clear();
    effectsInUse.clear();
    meshesInUse.clear();
}

// ---------------------------------------------------------------- triangles

bool CanvasRenderer::startTriangles()
{
    if (clip.width <= 0 || clip.height <= 0) {
        return false;
    }
    bool follows3d = !frame.draws3d.empty() && frame.draws3d.back().draws2dBefore == frame.draws.size();
    if (frame.draws.empty() || follows3d || frame.draws.back().clip != clip || frame.draws.back().effect != NoEffect) {
        addDraw();
    }
    kind = makeKind(CanvasKind::Plain, 0);
    return true;
}

bool CanvasRenderer::startTriangles(CanvasKind newKind, TextureId texture)
{
    if (!startTriangles()) {
        return false;
    }
    kind = makeKind(newKind, placeOf(texture));
    return true;
}

void CanvasRenderer::addDraw()
{
    auto& draw = frame.draws.emplace_back();
    draw.textures = textures;
    draw.clip = clip;
    draw.firstVertex = static_cast<uint32_t>(frame.vertices.size());
}

uint32_t CanvasRenderer::placeOf(TextureId texture)
{
    auto place = static_cast<uint32_t>(std::find(textures.begin(), textures.begin() + numTextures, texture) - textures.begin());
    if (place == numTextures) {
        if (numTextures == MaxCanvasTextures) {
            hasOtherTextures = true;
            textures = {};
            numTextures = 0;
            place = 0;
            addDraw();
        }
        textures[place] = texture;
        frame.draws.back().textures[place] = texture;
        numTextures++;
    }
    texturesInUse |= 1u << place;
    return place;
}

// So those of images that are gone don't take up places. If one frame needs more than fit, it's best
// to start each frame with none, because then its draws have the same textures as in the last frame.
void CanvasRenderer::forgetUnusedTextures()
{
    uint32_t numUsed = 0;
    if (!hasOtherTextures) {
        for (uint32_t place = 0; place < numTextures; place++) {
            if ((texturesInUse >> place & 1) != 0) {
                textures[numUsed++] = textures[place];
            }
        }
    }
    std::fill(textures.begin() + numUsed, textures.end(), NoTexture);
    numTextures = numUsed;
    texturesInUse = 0;
    hasOtherTextures = false;
}

CanvasVertex CanvasRenderer::makeVertex(Vec2d pos, Color c, Vec2d uv) const
{
    if (viewport != fullCanvas()) {
        pos.x = viewport.x + pos.x * viewport.width / frame.width;
        pos.y = viewport.y + pos.y * viewport.height / frame.height;
    }
    return {static_cast<float>(pos.x), static_cast<float>(pos.y),
            static_cast<float>(uv.x), static_cast<float>(uv.y), c, kind};
}

void CanvasRenderer::addVertex(Vec2d pos, Color c, Vec2d uv)
{
    frame.vertices.push_back(makeVertex(pos, c, uv));
    frame.draws.back().vertexCount++;
}

void CanvasRenderer::addQuad(const CanvasVertex& a, const CanvasVertex& b, const CanvasVertex& c, const CanvasVertex& d)
{
    // All at once, which is faster than one at a time
    frame.vertices.insert(frame.vertices.end(), {a, b, c, a, c, d});
    frame.draws.back().vertexCount += 6;
}

void CanvasRenderer::addQuad(Vec2d a, Vec2d b, Vec2d c, Vec2d d, Color color)
{
    addQuad(makeVertex(a, color), makeVertex(b, color), makeVertex(c, color), makeVertex(d, color));
}

void CanvasRenderer::fillPolygon(std::span<const Vec2d> points, Color c)
{
    if (c.a == 0) {
        return;
    }
    auto corners = withoutRepeats(points, true);
    if (corners.size() < 3 || !startTriangles()) {
        return;
    }

    if (isConvex(corners)) {
        // Every triangle can start at the same corner, which is much faster to work out
        for (size_t i = 2; i < corners.size(); i++) {
            addVertex(corners[0], c);
            addVertex(corners[i - 1], c);
            addVertex(corners[i], c);
        }
        return;
    }

    TPPLPoly polygon;
    polygon.Init(static_cast<long>(corners.size()));
    for (size_t i = 0; i < corners.size(); i++) {
        polygon[static_cast<int>(i)].x = corners[i].x;
        polygon[static_cast<int>(i)].y = corners[i].y;
    }
    polygon.SetOrientation(TPPL_ORIENTATION_CCW);

    TPPLPolyList triangles;
    TPPLPartition().Triangulate_EC(&polygon, &triangles);

    for (auto& triangle : triangles) {
        for (int i = 0; i < 3; i++) {
            addVertex(Vec2d{triangle[i].x, triangle[i].y}, c);
        }
    }
}

void CanvasRenderer::strokeLine(Vec2d start, Vec2d end, Color c)
{
    // Lines include the pixels at both of their ends
    Vec2d forward = (end - start).unit() * HalfLine;
    Vec2d side{-forward.y, forward.x};
    start = start - forward;
    end = end + forward;
    addQuad(start + side, end + side, end - side, start - side, c);
}

void CanvasRenderer::strokePath(std::span<const Vec2d> points, bool closed, Color c)
{
    if (c.a == 0) {
        return;
    }
    auto path = withoutRepeats(points, closed);
    if (path.empty() || !startTriangles()) {
        return;
    }
    if (path.size() == 2) {
        strokeLine(path[0], path[1], c);
        return;
    }
    if (path.size() == 1) {
        // Everything is at one place: draw a dot
        Vec2d p = path[0];
        addQuad(p + Vec2d{-HalfLine, -HalfLine}, p + Vec2d{HalfLine, -HalfLine},
                p + Vec2d{HalfLine, HalfLine}, p + Vec2d{-HalfLine, HalfLine}, c);
        return;
    }

    size_t numSegments = closed ? path.size() : path.size() - 1;

    if (!closed) {
        // Lines include the pixels at both of their ends
        path.front() = path.front() - (path[1] - path[0]).unit() * HalfLine;
        path.back() = path.back() + (path.back() - path[path.size() - 2]).unit() * HalfLine;
    }

    // From the middle of each segment to its left edge
    std::vector<Vec2d> sides(numSegments);
    for (size_t i = 0; i < numSegments; i++) {
        Vec2d direction = (path[(i + 1) % path.size()] - path[i]).unit();
        sides[i] = Vec2d{-direction.y, direction.x} * HalfLine;
    }

    // Where two segments meet, both use the corner of their edges, so there is no gap or
    // overlap. A very sharp corner would stick out too far, so there they just end.
    auto corner = [&](size_t segment, size_t neighbor) {
        Vec2d a = sides[segment];
        Vec2d b = sides[neighbor];
        double cosTurn = (a.x * b.x + a.y * b.y) / (HalfLine * HalfLine);
        return cosTurn > -0.5 ? (a + b) / (1 + cosTurn) : a;
    };

    for (size_t i = 0; i < numSegments; i++) {
        Vec2d start = path[i];
        Vec2d end = path[(i + 1) % path.size()];
        bool joinsPrevious = closed || i > 0;
        bool joinsNext = closed || i + 1 < numSegments;
        Vec2d startSide = joinsPrevious ? corner(i, (i + numSegments - 1) % numSegments) : sides[i];
        Vec2d endSide = joinsNext ? corner(i, (i + 1) % numSegments) : sides[i];
        addQuad(start + startSide, end + endSide, end - endSide, start - startSide, c);
    }
}

// ------------------------------------------------------------------- shapes

std::vector<Vec2d> CanvasRenderer::arcPoints(Vec2d center, double w, double h, double a, double alen)
{
    constexpr double FullCircle = std::numbers::pi * 2;
    constexpr double MaxError = 0.1; // how far the straight sides may be from the true curve

    double radius = std::max({std::abs(w), std::abs(h), 2.0}) / 2;
    double sideAngle = 2 * std::acos(1 - MaxError / radius);
    alen = std::clamp(alen, -FullCircle, FullCircle);
    int numSides = std::max(4, static_cast<int>(std::ceil(std::abs(alen) / sideAngle)));

    std::vector<Vec2d> points;
    points.reserve(numSides + 1);
    for (int i = 0; i <= numSides; i++) {
        double angle = a + alen * i / numSides;
        points.push_back(center + Vec2d{std::cos(angle) * w / 2, -std::sin(angle) * h / 2});
    }
    return points;
}

void CanvasRenderer::line(Vec2d p1, Vec2d p2, Color c)
{
    Vec2d start = p1 + PixelCenter;
    Vec2d end = p2 + PixelCenter;
    if (start.x == end.x && start.y == end.y) {
        strokePath({&start, 1}, false, c);
    }
    else if (c.a > 0 && startTriangles()) {
        strokeLine(start, end, c); // doesn't need any memory of its own, unlike a path
    }
}

void CanvasRenderer::ellipse(Vec2d center, double w, double h, Color c, Color f)
{
    // The back end's own ellipses are much faster than triangles. But they aren't right for tiny
    // ones, and the viewport would have to squeeze their border too.
    bool isTiny = std::abs(w) < 2 || std::abs(h) < 2;
    if (!isTiny && viewport == fullCanvas()) {
        if ((c.a > 0 || f.a > 0) && startTriangles()) {
            // Two triangles around it. Half of the border is outside of the edge, and the edge is blended.
            double right = std::abs(w) / 2 + 1.5;
            double down = std::abs(h) / 2 + 1.5;
            kind = makeKind(CanvasKind::Ellipse, static_cast<uint32_t>(frame.ellipses.size()));
            frame.ellipses.push_back({static_cast<float>(std::abs(w) / 2), static_cast<float>(std::abs(h) / 2), f});
            auto corner = [&](double x, double y) { return makeVertex({center.x + x, center.y + y}, c, {x, y}); };
            addQuad(corner(-right, -down), corner(right, -down), corner(right, down), corner(-right, down));
        }
        return;
    }

    auto points = arcPoints(center, w, h, 0, std::numbers::pi * 2);
    points.pop_back(); // the last point is the first one again
    fillPolygon(points, f);
    strokePath(points, true, c);
}

void CanvasRenderer::arc(Vec2d center, double w, double h, double a, double alen, Color c)
{
    strokePath(arcPoints(center, w, h, a, alen), false, c);
}

void CanvasRenderer::chord(Vec2d center, double w, double h, double a, double alen, Color c, Color f)
{
    auto points = arcPoints(center, w, h, a, alen);
    fillPolygon(points, f);
    strokePath(points, true, c);
}

void CanvasRenderer::pie(Vec2d center, double w, double h, double a, double alen, Color c, Color f)
{
    auto points = arcPoints(center, w, h, a, alen);
    points.push_back(center);
    fillPolygon(points, f);
    strokePath(points, true, c);
}

void CanvasRenderer::rect(Vec2d corner, double w, double h, Color c, Color f)
{
    double left = std::min(corner.x, corner.x + w);
    double top = std::min(corner.y, corner.y + h);
    double right = left + std::abs(w);
    double bottom = top + std::abs(h);

    auto box = [this](double x1, double y1, double x2, double y2, Color color) {
        if (x2 > x1 && y2 > y1) {
            addQuad(Vec2d{x1, y1}, Vec2d{x2, y1}, Vec2d{x2, y2}, Vec2d{x1, y2}, color);
        }
    };

    if ((c.a == 0 && f.a == 0) || !startTriangles()) {
        return;
    }
    if (f.a > 0) {
        box(left, top, right, bottom, f);
    }
    if (c.a > 0) {
        // The border is just inside the edge, and its four sides don't overlap
        double innerTop = std::min(top + 1, bottom);
        double innerBottom = std::max(bottom - 1, innerTop);
        double innerLeft = std::min(left + 1, right);
        double innerRight = std::max(right - 1, innerLeft);
        box(left, top, right, innerTop, c);
        box(left, innerBottom, right, bottom, c);
        box(left, innerTop, innerLeft, innerBottom, c);
        box(innerRight, innerTop, right, innerBottom, c);
    }
}

void CanvasRenderer::polygon(const std::vector<Vec2d>& points, Color border, Color fill)
{
    fillPolygon(points, fill);
    strokePath(shifted(points), true, border);
}

void CanvasRenderer::polygon(std::initializer_list<Vec2d> points, Color border, Color fill)
{
    fillPolygon(points, fill);
    strokePath(shifted(points), true, border);
}

void CanvasRenderer::polyline(const std::vector<Vec2d>& points, Color color)
{
    strokePath(shifted(points), false, color);
}

void CanvasRenderer::polyline(std::initializer_list<Vec2d> points, Color color)
{
    strokePath(shifted(points), false, color);
}

void CanvasRenderer::point(Vec2d pos, Color c)
{
    // A 2 x 2 square
    rect(pos - Vec2d{1, 1}, 2, 2, TRANSPARENT, c);
}

void CanvasRenderer::points(const std::vector<Vec2d>& points, Color c)
{
    for (auto& p : points) {
        point(p, c);
    }
}

void CanvasRenderer::points(std::initializer_list<Vec2d> points, Color c)
{
    for (auto& p : points) {
        point(p, c);
    }
}

// --------------------------------------------------------------------- text

void CanvasRenderer::text(Vec2d pos, const FontInfo& sizeAndFace, const std::string& str, Color textcolor,
                          HAlign hAlign, VAlign vAlign)
{
    textRenderer.draw(pos.x, pos.y, sizeAndFace, str, textcolor, hAlign, vAlign);
}

void CanvasRenderer::textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents)
{
    textRenderer.textExtents(sizeAndFace, str, extents);
}

double CanvasRenderer::textWidth(const FontInfo& sizeAndFace, const std::string& str)
{
    return textRenderer.textWidth(sizeAndFace, str);
}

std::vector<double> CanvasRenderer::getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text)
{
    return textRenderer.getCharacterXOffsets(sizeAndFace, startX, text);
}

// ------------------------------------------------------------------- images

void CanvasRenderer::drawImage(Vec2d center, double angle, double w, double h, const Image& img,
                               Vec2d src, double srcw, double srch, double alpha)
{
    if (!img.img || !startTriangles(CanvasKind::Picture, img.textureIndex())) {
        return;
    }
    if (imagesInUse.empty() || imagesInUse.back() != img.img) {
        imagesInUse.push_back(img.img);
    }

    Color color{255, 255, 255, static_cast<int>(std::lround(std::clamp(alpha, 0.0, 1.0) * 255))};
    double cosA = angle == 0 ? 1 : std::cos(angle); // most images aren't rotated
    double sinA = angle == 0 ? 0 : std::sin(angle);

    // sideX and sideY are 0 or 1
    auto corner = [&](int sideX, int sideY) {
        Vec2d offset{(sideX - 0.5) * w, (sideY - 0.5) * h};
        Vec2d rotated{offset.x * cosA - offset.y * sinA, offset.x * sinA + offset.y * cosA};
        Vec2d uv{(src.x + sideX * srcw) / img.width(), (src.y + sideY * srch) / img.height()};
        return makeVertex(center + rotated, color, uv);
    };

    addQuad(corner(0, 0), corner(1, 0), corner(1, 1), corner(0, 1));
}

void CanvasRenderer::image(Vec2d pos, const Image& img, double alpha)
{
    image(pos, img.width(), img.height(), img, alpha);
}

void CanvasRenderer::image(Vec2d pos, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    image(pos, srcw, srch, img, src, srcw, srch, alpha);
}

void CanvasRenderer::image(Vec2d pos, double w, double h, const Image& img, double alpha)
{
    image(pos, w, h, img, Vec2d{0, 0}, img.width(), img.height(), alpha);
}

void CanvasRenderer::image(Vec2d pos, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    // A negative size mirrors the image in the same place
    Vec2d center = pos + Vec2d{std::abs(w) / 2, std::abs(h) / 2};
    drawImage(center, 0, w, h, img, src, srcw, srch, alpha);
}

void CanvasRenderer::imageC(Vec2d center, double angle, const Image& img, double alpha)
{
    imageC(center, angle, img.width(), img.height(), img, alpha);
}

void CanvasRenderer::imageC(Vec2d center, double angle, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    drawImage(center, angle, srcw, srch, img, src, srcw, srch, alpha);
}

void CanvasRenderer::imageC(Vec2d center, double angle, double w, double h, const Image& img, double alpha)
{
    drawImage(center, angle, w, h, img, Vec2d{0, 0}, img.width(), img.height(), alpha);
}

void CanvasRenderer::imageC(Vec2d center, double angle, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha)
{
    drawImage(center, angle, w, h, img, src, srcw, srch, alpha);
}

// ------------------------------------------------------------------ effects

std::shared_ptr<EffectInternal> CanvasRenderer::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    if (!hasEffects()) {
        return Canvas2d::createEffect(code, name, blend); // says so
    }
    return std::make_shared<RendererEffect>(backend, backend.createEffect(code, name, blend));
}

void CanvasRenderer::drawEffect(Vec2d corner, double w, double h, const Effect& effect, const std::vector<Image>& images, const EffectNumbers& numbers)
{
    int numImages = effect.internal()->numImages();
    if (static_cast<int>(images.size()) < numImages) {
        throw std::runtime_error("This effect needs " + std::to_string(numImages) + " images, but got " + std::to_string(images.size()));
    }
    if (images.size() > MaxEffectImages) {
        throw std::runtime_error("An effect can use at most " + std::to_string(MaxEffectImages) + " images");
    }
    if (numbers.bytes().size() > sizeof(CanvasEffectNumbers)) {
        throw std::runtime_error("An effect can use at most " + std::to_string(MaxEffectNumbers) + " numbers");
    }
    bool isLoaded = std::ranges::all_of(images, [](const Image& image) { return image.img != nullptr; });
    if (!isLoaded || !startTriangles()) {
        return;
    }

    if (frame.draws.back().vertexCount > 0) {
        addDraw();
    }
    auto& draw = frame.draws.back();
    draw.effect = effect.internal()->effectIndex();
    draw.effectNumbers = static_cast<uint32_t>(frame.effectNumbers.size());
    draw.textures = {};
    for (size_t i = 0; i < images.size(); i++) {
        draw.textures[i] = images[i].textureIndex();
        imagesInUse.push_back(images[i].img);
    }
    effectsInUse.push_back(effect.internal());

    auto& values = frame.effectNumbers.emplace_back(); // all 0
    if (!numbers.bytes().empty()) {
        std::memcpy(values.data(), numbers.bytes().data(), numbers.bytes().size());
    }

    addQuad(makeVertex(corner, WHITE, {0, 0}), makeVertex(corner + Vec2d{w, 0}, WHITE, {1, 0}),
            makeVertex(corner + Vec2d{w, h}, WHITE, {1, 1}), makeVertex(corner + Vec2d{0, h}, WHITE, {0, 1}));
}

// ------------------------------------------------------- clip and viewport

bool CanvasRenderer::isClipped(Vec2d pos) const
{
    if (clipStack.empty()) {
        return false;
    }
    auto& c = clipStack.back();
    return pos.x < c.x || pos.y < c.y || pos.x >= c.x + c.width || pos.y >= c.y + c.height;
}

void CanvasRenderer::pushClip(int x, int y, int w, int h, bool replace)
{
    CanvasRect rect{x, y, std::max(0, w), std::max(0, h)};
    if (!replace && !clipStack.empty()) {
        rect = intersect(rect, clipStack.back());
    }
    clipStack.push_back(rect);
    setClip(rect.x, rect.y, rect.width, rect.height);
}

void CanvasRenderer::popClip()
{
    if (!clipStack.empty()) {
        clipStack.pop_back();
    }
    if (clipStack.empty()) {
        resetClip();
    }
    else {
        auto& rect = clipStack.back();
        setClip(rect.x, rect.y, rect.width, rect.height);
    }
}

void CanvasRenderer::setClip(int x, int y, int w, int h)
{
    clip = intersect({x, y, w, h}, fullCanvas());
    sharedSettingsChanged3d();
}

void CanvasRenderer::resetClip()
{
    clip = fullCanvas();
    sharedSettingsChanged3d();
}

void CanvasRenderer::setViewport(int x, int y, int w, int h)
{
    drawDetailMarkers();
    viewport = {x, y, w, h};
    viewChanged = true;
    sharedSettingsChanged3d();
}

void CanvasRenderer::resetViewport()
{
    drawDetailMarkers();
    viewport = fullCanvas();
    viewChanged = true;
    sharedSettingsChanged3d();
}

} // namespace mssm
