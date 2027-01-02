// The 3D half of CanvasRenderer

#include "canvasrenderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <optional>
#include <stdexcept>

#include "canvasmeshloader.h"

namespace mssm {

namespace {

// A perspective view of what is between near and far. fov is the angle from the bottom of
// the screen to the top, in radians.
void perspective(mat4x4& m, double fov, double aspect, double near, double far)
{
    double scale = 1 / std::tan(fov / 2);
    const mat4x4 result = {
        {static_cast<float>(scale / aspect), 0, 0, 0},
        {0, static_cast<float>(scale), 0, 0},
        {0, 0, static_cast<float>(-far / (far - near)), -1},
        {0, 0, static_cast<float>(-near * far / (far - near)), 0},
    };
    mat4x4_dup(m, result);
}

// The part of a view that counts, from -1 to 1
struct ViewEdges {
    float left{-1};
    float right{1};
    float top{1};
    float bottom{-1};
};

// Whether any of the box could be in the view. It can also be true for a box just outside.
bool isInView(const MeshBox& box, const mat4x4& model, const mat4x4& viewProjection, const ViewEdges& view)
{
    mat4x4 toScreen;
    mat4x4_mul(toScreen, viewProjection, model);

    // A point x, y, z, w on the screen is on the inner side of an edge if these add up to 0 or
    // more, after multiplying. For example, x / w >= left is the same as x - left * w >= 0.
    const vec4 edges[] = {
        {1, 0, 0, -view.left}, {-1, 0, 0, view.right}, {0, 1, 0, -view.bottom}, {0, -1, 0, view.top}, {0, 0, 1, 0}, {0, 0, -1, 1},
    };
    for (auto& edge : edges) {
        // How far inside the box's center is, and how much farther its farthest corner is
        float center = vec4_mul_inner(edge, toScreen[3]);
        float farther = 0;
        const float centers[] = {box.center.x, box.center.y, box.center.z};
        const float halfSizes[] = {box.halfSize.x, box.halfSize.y, box.halfSize.z};
        for (int i = 0; i < 3; i++) {
            float perUnit = vec4_mul_inner(edge, toScreen[i]);
            center += perUnit * centers[i];
            farther += std::abs(perUnit) * halfSizes[i];
        }
        if (center + farther < 0) {
            return false;
        }
    }
    return true;
}

// How far to the sides each of a light's six views sees at a distance of 1. With 1 they would just
// touch, but looking up a shadow at the edge of a view also needs some pixels around it.
constexpr double SixViewsSlope = 1.02;

// What a light sees in one direction, up to far. See CanvasShadows::lightViews. The middle of the view
// can be to the right and above of where it looks. How far is for a distance of 1.
void viewFromLight(mat4x4& result, const Vec3d& light, const Vec3d& forward, double slope, double far, Vec2d middle = {0, 0})
{
    double near = far / 1000;
    Vec3d ahead = light + forward;
    const vec3 eye = {static_cast<float>(light.x), static_cast<float>(light.y), static_cast<float>(light.z)};
    const vec3 target = {static_cast<float>(ahead.x), static_cast<float>(ahead.y), static_cast<float>(ahead.z)};
    const vec3 up = {std::abs(forward.y) > 0.9 ? 1.0f : 0.0f, std::abs(forward.y) > 0.9 ? 0.0f : 1.0f, 0}; // any other direction
    mat4x4 view;
    mat4x4_look_at(view, eye, target, up);
    const mat4x4 projection = {
        {static_cast<float>(1 / slope), 0, 0, 0},
        {0, static_cast<float>(1 / slope), 0, 0},
        {static_cast<float>(middle.x / slope), static_cast<float>(middle.y / slope), static_cast<float>(near / (far - near)), -1},
        {0, 0, static_cast<float>(near * far / (far - near)), 0},
    };
    mat4x4_mul(result, projection, view);
}

// A box along x, y and z. Finding out where one of these is takes less time than for a turned one.
struct StraightBox {
    float center[3];
    float halfSize[3];
};

// The smallest one around a mesh's turned box
StraightBox straightBoxAround(const MeshBox& box, const mat4x4& model)
{
    const float centers[] = {box.center.x, box.center.y, box.center.z};
    const float halfSizes[] = {box.halfSize.x, box.halfSize.y, box.halfSize.z};
    StraightBox result;
    for (int axis = 0; axis < 3; axis++) {
        result.center[axis] = model[3][axis];
        result.halfSize[axis] = 0;
        for (int i = 0; i < 3; i++) {
            result.center[axis] += model[i][axis] * centers[i];
            result.halfSize[axis] += std::abs(model[i][axis]) * halfSizes[i];
        }
    }
    return result;
}

// The sides of a light's view. A point is on the inner side of one if its x, y, z and 1 add up to 0 or
// more, after multiplying.
struct ViewSides {
    vec4 sides[4];

    explicit ViewSides(const mat4x4& view)
    {
        for (int i = 0; i < 4; i++) {
            sides[0][i] = view[i][3] + view[i][0];
            sides[1][i] = view[i][3] - view[i][0];
            sides[2][i] = view[i][3] + view[i][1];
            sides[3][i] = view[i][3] - view[i][1];
        }
    }

    // Whether any of the box could be in the view. It can also be true for a box just outside.
    bool have(const StraightBox& box) const
    {
        for (auto& side : sides) {
            float center = side[3];
            float farther = 0; // how much farther inside its farthest corner is
            for (int axis = 0; axis < 3; axis++) {
                center += side[axis] * box.center[axis];
                farther += std::abs(side[axis]) * box.halfSize[axis];
            }
            if (center + farther < 0) {
                return false;
            }
        }
        return true;
    }
};

// Which of a light's six views any of the box could be in, with a bit for each view. This runs for
// every copy of every mesh.
uint8_t viewsWith(const StraightBox& box, const Vec3f& light)
{
    const float lights[] = {light.x, light.y, light.z};
    float center[3]; // from the light
    const auto& halfSize = box.halfSize;
    for (int axis = 0; axis < 3; axis++) {
        center[axis] = box.center[axis] - lights[axis];
    }

    float nearestSide[3]; // the least that it is to the side of the light
    for (int axis = 0; axis < 3; axis++) {
        nearestSide[axis] = std::abs(center[axis]) - halfSize[axis];
    }
    uint32_t views = 0;
    for (int axis = 0; axis < 3; axis++) {
        float side = std::max({nearestSide[(axis + 1) % 3], nearestSide[(axis + 2) % 3], 0.0f}) / static_cast<float>(SixViewsSlope);
        views |= static_cast<uint32_t>(halfSize[axis] + center[axis] >= side) << (2 * axis);
        views |= static_cast<uint32_t>(halfSize[axis] - center[axis] >= side) << (2 * axis + 1);
    }
    return static_cast<uint8_t>(views);
}

// 0 for NaN
CanvasMesh& canvasMeshOf(const StaticMesh& mesh)
{
    auto* canvasMesh = dynamic_cast<CanvasMesh*>(mesh.internal.get());
    if (!canvasMesh) {
        throw std::logic_error("This mesh was made for a different graphics back end");
    }
    return *canvasMesh;
}

float zeroToOne(double value)
{
    return value > 0 ? static_cast<float>(std::min(value, 1.0)) : 0.0f;
}

// 1 for what isn't a number
double zeroOrMore(double value)
{
    return std::isfinite(value) ? std::max(value, 0.0) : 1;
}

constexpr double MaxGlow = 100; // more doesn't look different
constexpr double MaxExposure = 1000;
constexpr double MaxOcclusion = 100;
constexpr double MaxOcclusionDistance = 1e9; // its square still fits in a float

constexpr double MaxWind = 1000;
constexpr double MaxSway = 1000;

// The farthest that the wind can move any part of a plant in any direction, for how high it is and how far
// it reaches to the side. The numbers are from swayed in wind.wgsl, with the largest gust.
float farthestSway(const CanvasWind& wind, float sway, float height, float reach)
{
    const float speed = std::hypot(wind.speed[0], wind.speed[1]);
    const float bend = std::min(1.7f * 0.006f * speed * sway, 1.0f) * height;
    const float shake = 0.0035f * speed * std::min(sway, 1.0f);
    return bend + shake * (reach + std::numbers::sqrt3_v<float> * height);
}

// A box that it stays in, both in the mesh's coordinates
MeshBox swayingBox(const MeshBox& box, const CanvasWind& wind, const CanvasInstance& instance)
{
    if (instance.sway <= 0) {
        return box;
    }
    const float reach = std::hypot(std::abs(box.center.x) + box.halfSize.x, std::abs(box.center.z) + box.halfSize.z);
    const float more = farthestSway(wind, instance.sway, instance.swayHeight, reach);
    return {box.center, {box.halfSize.x + more, box.halfSize.y + more, box.halfSize.z + more}};
}

bool isSame(const Vec3d& a, const Vec3d& b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool isSame(const CameraParams& a, const CameraParams& b)
{
    return isSame(a.camera, b.camera) && isSame(a.target, b.target) && isSame(a.up, b.up) && a.fov == b.fov
           && a.near == b.near && a.far == b.far;
}

} // namespace

void CanvasRenderer::calcViewProjection(mat4x4& result, const CameraParams& from) const
{
    const vec3 eye = {static_cast<float>(from.camera.x), static_cast<float>(from.camera.y), static_cast<float>(from.camera.z)};
    const vec3 target = {static_cast<float>(from.target.x), static_cast<float>(from.target.y), static_cast<float>(from.target.z)};
    const vec3 up = {static_cast<float>(from.up.x), static_cast<float>(from.up.y), static_cast<float>(from.up.z)};
    mat4x4 view;
    mat4x4_look_at(view, eye, target, up);

    mat4x4 projection;
    perspective(projection, from.fov, static_cast<double>(frame.width) / frame.height, from.near, from.far);

    // Squeezes the picture into the viewport
    mat4x4 toViewport;
    mat4x4_identity(toViewport);
    toViewport[0][0] = static_cast<float>(viewport.width) / frame.width;
    toViewport[1][1] = static_cast<float>(viewport.height) / frame.height;
    toViewport[3][0] = static_cast<float>(2 * viewport.x + viewport.width) / frame.width - 1;
    toViewport[3][1] = 1 - static_cast<float>(2 * viewport.y + viewport.height) / frame.height;

    mat4x4 squeezed;
    mat4x4_mul(squeezed, toViewport, projection);
    mat4x4_mul(result, squeezed, view);
}

void CanvasRenderer::updateViewProjection()
{
    if (viewChanged) {
        calcViewProjection(viewProjection, camera);
        // The viewport can squeeze the picture more in one direction than in the other
        double height = std::max<double>(viewport.height, static_cast<double>(viewport.width) * frame.height / frame.width);
        pixelsPerUnit = static_cast<float>(height / (2 * std::tan(camera.fov / 2)));
        viewChanged = false;
    }
}

bool CanvasRenderer::canSee(const MeshBox& box, const mat4x4& model)
{
    updateViewProjection();
    // The part of the screen that shows. It's 1 larger on each side, because the back end rounds
    // it to whole pixels.
    CanvasRect visible = intersect(clip, viewport);
    return isInView(box, model, viewProjection,
                    {.left = 2.0f * (visible.x - 1) / frame.width - 1,
                     .right = 2.0f * (visible.x + visible.width + 1) / frame.width - 1,
                     .top = 1 - 2.0f * (visible.y - 1) / frame.height,
                     .bottom = 1 - 2.0f * (visible.y + visible.height + 1) / frame.height});
}

MeshId CanvasRenderer::versionToDraw(CanvasMesh& mesh, const std::optional<MeshBox>& box, const mat4x4& model)
{
    if (!box || !mesh.hasSimplerVersions()) {
        return mesh.id();
    }
    updateViewProjection();
    auto [distance, scale] = nearestPoint(*box, model);
    return versionToDraw(mesh, distance, scale);
}

CanvasRenderer::Nearest CanvasRenderer::nearestPoint(const MeshBox& box, const mat4x4& model) const
{
    const Vec3f& c = box.center;
    float offset = 0; // from the camera to the center, squared
    float scale = 0;  // the largest, also squared
    const float eye[] = {static_cast<float>(camera.camera.x), static_cast<float>(camera.camera.y), static_cast<float>(camera.camera.z)};
    for (int i = 0; i < 3; i++) {
        float d = model[0][i] * c.x + model[1][i] * c.y + model[2][i] * c.z + model[3][i] - eye[i];
        offset += d * d;
        scale = std::max(scale, model[i][0] * model[i][0] + model[i][1] * model[i][1] + model[i][2] * model[i][2]);
    }
    scale = std::sqrt(scale);
    const Vec3f& half = box.halfSize;
    float radius = std::sqrt(half.x * half.x + half.y * half.y + half.z * half.z) * scale;
    return {std::sqrt(offset) - radius, scale};
}

CanvasRenderer::Range CanvasRenderer::distancesTo(const CopiesArea& area) const
{
    const Vec3d eye = camera.camera;
    float nearest = 0;
    float farthest = 0;
    auto addAxis = [&](double from, float center, float halfSize) {
        float toCenter = std::abs(static_cast<float>(from) - center);
        float outside = std::max(toCenter - halfSize, 0.0f);
        nearest += outside * outside;
        farthest += (toCenter + halfSize) * (toCenter + halfSize);
    };
    addAxis(eye.x, area.center.x, area.halfSize.x);
    addAxis(eye.y, area.center.y, area.halfSize.y);
    addAxis(eye.z, area.center.z, area.halfSize.z);
    return {std::sqrt(nearest), std::sqrt(farthest)};
}

std::optional<MeshId> CanvasRenderer::versionToDraw(CanvasMesh& mesh, const CopiesArea& area)
{
    if (!mesh.hasSimplerVersions()) {
        return mesh.id();
    }
    updateViewProjection();
    auto [nearest, farthest] = distancesTo(area);
    MeshId version = versionToDraw(mesh, nearest, area.largestScale);
    bool   isSame = version == versionToDraw(mesh, farthest, area.largestScale);
    return isSame ? std::optional{version} : std::nullopt;
}

// The distance is to the nearest point
MeshId CanvasRenderer::versionToDraw(const CanvasMesh& mesh, float distance, float scale) const
{
    return mesh.idWithin(maxErrorAt(distance, scale));
}

float CanvasRenderer::maxErrorAt(float distance, float scale) const
{
    const float maxPixels = static_cast<float>(0.5 / farDetail); // that its surface can move
    return distance > 0 && scale > 0 ? maxPixels * distance / (pixelsPerUnit * scale) : 0.0f;
}

float CanvasRenderer::toNextShape(const CanvasMesh& mesh, MeshId version, const mat4x4& model)
{
    updateViewProjection();
    auto [distance, scale] = nearestPoint(mesh.getBox(), model);
    return mesh.toNextShape(version, maxErrorAt(distance, scale));
}

float CanvasRenderer::farPicturePart(const FarPicture& picture, float distance, float scale) const
{
    // The pictures are 128 pixels wide, so they would look sharp for longer, but not like something solid. Between
    // these two widths, some pixels show the mesh and the others show the picture.
    constexpr double MostPixels = 96;
    constexpr double PixelsAtEnd = 76;
    if (picture.radius <= 0) {
        return 0;
    }
    const double distanceAtOnePixel = 2 * picture.radius * scale * pixelsPerUnit * farDetail;
    const double start = distanceAtOnePixel / MostPixels;
    const double end = distanceAtOnePixel / PixelsAtEnd;
    return static_cast<float>(std::clamp((distance - start) / (end - start), 0.0, 1.0));
}

bool CanvasRenderer::leavesOutAll(const FarPicture& picture, const CopiesArea& area)
{
    if (picture.radius <= 0) {
        return false;
    }
    updateViewProjection();
    auto [nearest, farthest] = distancesTo(area);
    return picture.isThis ? area.smallestScale > 0 && farPicturePart(picture, farthest, area.smallestScale) <= 0
                          : farPicturePart(picture, nearest, area.largestScale) >= 1;
}

// ------------------------------------------------------------------ lights

// Every pixel goes through all of the lights, so it's worth leaving some out
void CanvasRenderer::removeHiddenLights()
{
    if (frame.lights.empty()) {
        return;
    }
    // Most frames only have one camera, and then all of the draws have the same matrix
    std::vector<const mat4x4*> cameras;
    for (auto& draw : frame.draws3d) {
        auto isSameCamera = [&draw](const mat4x4* camera) { return std::memcmp(camera, &draw.viewProjection, sizeof(mat4x4)) == 0; };
        if (std::ranges::none_of(cameras, isSameCamera)) {
            cameras.push_back(&draw.viewProjection);
        }
    }
    mat4x4 model;
    mat4x4_identity(model);
    std::erase_if(frame.lights, [&](const CanvasLight& light) {
        const MeshBox box{light.position, {light.distance, light.distance, light.distance}};
        return std::ranges::none_of(cameras, [&](const mat4x4* camera) { return isInView(box, model, *camera, {}); });
    });
}

// ----------------------------------------------------------------- shadows

void CanvasRenderer::setShadowDistance(double distance)
{
    shadowDistance = distance;
    sharedSettingsChanged3d();
}

void CanvasRenderer::setShadowMapSize(int size)
{
    if (size != frame.shadows.mapSize) {
        frame.shadows.mapSize = size;
        sharedSettingsChanged3d();
    }
}

bool CanvasRenderer::updateShadows()
{
    if (shadowsChanged) {
        shadowsChanged = false;
        if (shadowDistance <= 0 || frame.shadows.mapSize <= 0) {
            hasShadows = false;
        }
        else if (frame.shadows.distance > 0) {
            hasShadows = isSame(camera, shadowCamera) && lightPosition.x == shadowLight.x
                         && lightPosition.y == shadowLight.y && lightPosition.z == shadowLight.z;
        }
        else {
            hasShadows = startShadows();
        }
    }
    return hasShadows;
}

CanvasRenderer::Ball CanvasRenderer::ballUpTo(double distance) const
{
    // This part is a cone from the camera to the corners of the screen, with a round end. This is the
    // smallest ball around it.
    double upward = std::tan(camera.fov / 2);
    double angle = std::atan(std::hypot(upward, upward * frame.width / frame.height));
    bool isWide = angle > std::numbers::pi / 4;
    double radius = distance * (isWide ? std::sin(angle) : 0.5 / std::cos(angle));
    return {camera.camera + camera.ForwardDir() * (isWide ? distance * std::cos(angle) : radius), radius};
}

bool CanvasRenderer::startShadows()
{
    // Every change to where the light looks moves the edges of the shadows a little. So the ball only
    // moves in larger steps, and is large enough to have everything in it until the next one.
    Ball everything = ballUpTo(shadowDistance);
    auto& center = everything.center;
    double step = everything.radius / 8;
    everything.radius += step * std::sqrt(3) / 2;
    center = {std::round(center.x / step) * step, std::round(center.y / step) * step, std::round(center.z / step) * step};

    // Three views are enough if the light is so far away that it sees all of the ball without looking
    // very far to the sides, which would make the shadows much less sharp
    constexpr double MaxSlope = 2.5;
    double distance = (center - Vec3d{lightPosition}).magnitude();
    if (!std::isfinite(distance)) {
        return false;
    }
    if (distance > everything.radius && everything.radius / std::sqrt(distance * distance - everything.radius * everything.radius) < MaxSlope) {
        setThreeLightViews(everything);
    }
    else {
        setSixLightViews(distance + everything.radius);
    }
    frame.shadows.distance = static_cast<float>(shadowDistance);
    shadowCamera = camera;
    shadowLight = lightPosition;
    frame.shadows.lightPosition = Vec3f{lightPosition};
    return true;
}

void CanvasRenderer::setThreeLightViews(const Ball& everything)
{
    auto& shadows = frame.shadows;
    shadows.numViews = 3;
    Vec3d light{lightPosition};
    double distance = (everything.center - light).magnitude();
    double far = distance + everything.radius;
    Vec3d forward = (everything.center - light) / distance;
    viewFromLight(shadows.lightViews[2], light, forward, everything.radius / std::sqrt(distance * distance - everything.radius * everything.radius), far);

    // The other two follow the camera all the time. They look in the same direction and only move by
    // whole pixels of the map, so that doesn't change the shadows.
    auto& toView = shadows.lightViews[2];
    auto directionOf = [&](int row) { // to the right or up, as the light sees it
        return Vec3d{toView[0][row], toView[1][row], toView[2][row]}.unit();
    };
    const Vec3d right = directionOf(0);
    const Vec3d up = directionOf(1);
    constexpr double Parts[] = {1.0 / 12, 1 / 3.5}; // how much of the distance they have
    for (int view = 0; view < 2; view++) {
        auto [center, radius] = ballUpTo(shadowDistance * Parts[view]);
        Vec3d toCenter = center - light;
        double ahead = dotProduct(toCenter, forward);
        // From where to where the ball is, at a distance of 1
        auto edges = [&, radius = radius](double side) {
            double angle = std::atan2(side, ahead);
            double around = std::asin(std::min(radius / std::hypot(side, ahead), 1.0));
            return std::pair{std::tan(angle - around), std::tan(angle + around)};
        };
        auto [left, rightmost] = edges(dotProduct(toCenter, right));
        auto [bottom, top] = edges(dotProduct(toCenter, up));
        // Pixels of another size would also change the shadows, so there are only a few sizes
        double slope = std::max(rightmost - left, top - bottom) / 2 * (1 + 2.0 / shadows.viewSize());
        slope = std::exp2(std::ceil(std::log2(slope) * 4) / 4);
        double pixel = 2 * slope / shadows.viewSize();
        auto toPixel = [pixel](double place) { return std::round(place / pixel) * pixel; };
        viewFromLight(shadows.lightViews[view], light, forward, slope, far, {toPixel((left + rightmost) / 2), toPixel((bottom + top) / 2)});
    }
}

void CanvasRenderer::setSixLightViews(double far)
{
    auto& shadows = frame.shadows;
    shadows.numViews = 6;
    Vec3d light{lightPosition};
    for (int view = 0; view < 6; view++) {
        double along = view % 2 == 0 ? 1 : -1;
        int axis = view / 2;
        viewFromLight(shadows.lightViews[view], light, {axis == 0 ? along : 0, axis == 1 ? along : 0, axis == 2 ? along : 0}, SixViewsSlope, far);
    }
}

void CanvasRenderer::addBones(CanvasInstance& instance, std::span<const BoneMatrix> bones, const std::optional<MeshBox>& box)
{
    instance.firstBone = static_cast<uint32_t>(frame.bones.size());
    frame.bones.insert(frame.bones.end(), bones.begin(), bones.end());
    if (!bones.empty() && box) {
        bentBoxes.insert_or_assign(instance.firstBone, *box);
    }
}

std::vector<CanvasInstance>& CanvasRenderer::hiddenCopies(const StaticMesh& mesh, const CanvasMesh& canvasMesh, MeshId version)
{
    auto [found, isNew] = hiddenCasterOf.try_emplace(version, hiddenCasters.size());
    if (isNew) {
        hiddenCasters.push_back({version, canvasMesh.getBoneCount() == 0 ? &canvasMesh.getBox() : nullptr, {},
                                 canvasMesh.isCutOut() ? canvasMesh.getTexture()->textureIndex() : NoTexture});
        meshesInUse.push_back(mesh.internal);
    }
    return hiddenCasters[found->second].instances;
}

void CanvasRenderer::collectCasters()
{
    auto& casters = frame.shadows.casters;
    casterBoxes.clear();
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        if (drawsCast[i]) {
            auto& draw = frame.draws3d[i];
            casters.push_back({draw.mesh, draw.firstVertex, draw.vertexCount, draw.firstInstance, draw.instanceCount, 0, draw.isCutOut ? draw.texture : NoTexture});
            casterBoxes.push_back(drawBoxes[i]);
        }
    }
    for (auto& hidden : hiddenCasters) {
        casters.push_back({hidden.mesh, 0, 0, static_cast<uint32_t>(frame.instances.size()), static_cast<uint32_t>(hidden.instances.size()), 0, hidden.cutOutTexture});
        casterBoxes.push_back(hidden.box);
        frame.instances.insert(frame.instances.end(), hidden.instances.begin(), hidden.instances.end());
    }
    if (!casters.empty()) {
        sortCastersByView();
    }
}

// Many copies are only in one or two of the views, so drawing all of them in each view would take
// several times as long
void CanvasRenderer::sortCastersByView()
{
    auto& shadows = frame.shadows;
    constexpr uint8_t AllViews = 0b111111;
    viewsOfInstances.clear();
    std::vector<ViewSides> threeViews;
    if (shadows.numViews == 3) {
        for (int view = 0; view < 3; view++) {
            threeViews.emplace_back(shadows.lightViews[view]);
        }
    }
    auto viewsWithBox = [&](const StraightBox& box) {
        if (threeViews.empty()) {
            return viewsWith(box, shadowLight);
        }
        uint8_t views = 0;
        for (int view = 0; view < 3; view++) {
            views |= static_cast<uint8_t>(threeViews[view].have(box) << view);
        }
        return views;
    };
    for (size_t i = 0; i < shadows.casters.size(); i++) {
        auto& caster = shadows.casters[i];
        for (uint32_t copy = 0; copy < caster.instanceCount; copy++) {
            auto& instance = frame.instances[caster.firstInstance + copy];
            const MeshBox* box = casterBoxes[i];
            if (!box && caster.mesh != NoMesh) {
                auto bent = bentBoxes.find(instance.firstBone);
                box = bent == bentBoxes.end() ? nullptr : &bent->second;
            }
            viewsOfInstances.push_back(box ? viewsWithBox(straightBoxAround(swayingBox(*box, frame.wind, instance), instance.model)) : AllViews);
        }
    }

    sortedCasters.clear();
    for (uint32_t view = 0; view < static_cast<uint32_t>(shadows.numViews); view++) {
        const uint8_t* views = viewsOfInstances.data();
        for (auto& caster : shadows.casters) {
            auto isInThis = [view](uint8_t bits) { return (bits >> view & 1) != 0; };
            auto numInThis = static_cast<uint32_t>(std::count_if(views, views + caster.instanceCount, isInThis));
            if (numInThis > 0) {
                auto& sorted = sortedCasters.emplace_back(caster);
                sorted.view = view;
                sorted.instanceCount = numInThis;
                if (numInThis < caster.instanceCount) { // otherwise they are already together
                    sorted.firstInstance = static_cast<uint32_t>(frame.instances.size());
                    for (uint32_t copy = 0; copy < caster.instanceCount; copy++) {
                        if (isInThis(views[copy])) {
                            frame.instances.push_back(frame.instances[caster.firstInstance + copy]);
                        }
                    }
                }
            }
            views += caster.instanceCount;
        }
    }
    shadows.casters.swap(sortedCasters);
}

// ------------------------------------------------------- ambient occlusion

void CanvasRenderer::setAmbientOcclusion(double distance, double amount)
{
    occlusionDistance = std::min(zeroOrMore(distance), MaxOcclusionDistance);
    occlusionAmount = std::min(zeroOrMore(amount), MaxOcclusion);
    sharedSettingsChanged3d();
}

void CanvasRenderer::setOcclusionAllowed(bool allowed)
{
    if (allowed != isOcclusionAllowed) {
        isOcclusionAllowed = allowed;
        sharedSettingsChanged3d();
    }
}

bool CanvasRenderer::updateOcclusion()
{
    if (occlusionChanged) {
        occlusionChanged = false;
        if (!isOcclusionAllowed || occlusionDistance <= 0 || occlusionAmount <= 0) {
            hasOcclusion = false;
        }
        else if (frame.occlusion.distance > 0) {
            updateViewProjection();
            hasOcclusion = std::memcmp(viewProjection, occlusionView, sizeof(mat4x4)) == 0;
        }
        else {
            hasOcclusion = startOcclusion();
        }
    }
    return hasOcclusion;
}

bool CanvasRenderer::startOcclusion()
{
    updateViewProjection();

    // The numbers are more precise if they are from the camera, and not from the middle of the world
    mat4x4 fromCamera;
    mat4x4_dup(fromCamera, viewProjection);
    auto eye = Vec3f{camera.camera};
    mat4x4_translate_in_place(fromCamera, eye.x, eye.y, eye.z);
    auto& occlusion = frame.occlusion;
    mat4x4_invert(occlusion.toPlace, fromCamera);
    for (auto& column : occlusion.toPlace) {
        if (!std::isfinite(column[0] + column[1] + column[2] + column[3])) {
            return false; // such as when the camera is at its target
        }
    }
    constexpr double Strength = 2.5; // chosen by how it looks
    occlusion.distance = static_cast<float>(occlusionDistance);
    occlusion.strength = static_cast<float>(Strength * occlusionAmount);
    occlusion.scale = static_cast<float>(0.5 / std::tan(camera.fov / 2) * viewport.height / frame.height);
    mat4x4_dup(occlusionView, viewProjection);
    return true;
}

// --------------------------------------------------------------------- sky

void CanvasRenderer::setSky(const Image& panorama, double turnLeft)
{
    sky = panorama.img;
    skyTurn = std::isfinite(turnLeft) ? std::remainder(turnLeft, 2 * std::numbers::pi) : 0;
    sharedSettingsChanged3d();
}

void CanvasRenderer::clearSky()
{
    sky = nullptr;
    sharedSettingsChanged3d();
}

void CanvasRenderer::setSkyLight(double amount)
{
    skyLight = zeroOrMore(amount);
    sharedSettingsChanged3d();
}

void CanvasRenderer::setExposure(double amount)
{
    exposure = std::min(zeroOrMore(amount), MaxExposure);
    sharedSettingsChanged3d();
}

void CanvasRenderer::setHaze(double distance, double height)
{
    // How much of something is left, or how much haze there is, halves at each of these
    auto halvesAt = [](double length) { return std::isfinite(length) && length > 0 ? std::min(std::numbers::ln2 / length, 1e9) : 0; };
    haze = halvesAt(distance);
    hazeFall = halvesAt(height);
    sharedSettingsChanged3d();
}

void CanvasRenderer::setWind(Vec3d velocity)
{
    const double speed = std::hypot(velocity.x, velocity.z);
    const double part = !std::isfinite(speed) ? 0 : speed > MaxWind ? MaxWind / speed : 1;
    frame.wind.speed[0] = part > 0 ? static_cast<float>(velocity.x * part) : 0;
    frame.wind.speed[1] = part > 0 ? static_cast<float>(velocity.z * part) : 0;
}

// The distance is added up, so gusts don't jump when the wind changes
void CanvasRenderer::moveWind(double seconds)
{
    windTime = std::fmod(windTime + seconds, CanvasWind::TimePeriod);
    frame.wind.time = static_cast<float>(windTime);
    for (int i = 0; i < 2; i++) {
        airMoved[i] = std::fmod(airMoved[i] + frame.wind.speed[i] * seconds, CanvasWind::MovedPeriod);
        frame.wind.moved[i] = static_cast<float>(airMoved[i]);
    }
}

void CanvasRenderer::setGlow(double amount)
{
    glow = zeroOrMore(amount);
}

void CanvasRenderer::setBrightGlow(double amount)
{
    brightGlow = std::min(zeroOrMore(amount), MaxGlow);
    sharedSettingsChanged3d();
}

// The back ends draw halos around glowing shapes with 8 bits per color, so the strongest one uses all of them
void CanvasRenderer::scaleHalos()
{
    for (auto& draw : frame.draws3d) {
        frame.hasBrightHalos |= draw.brightHalo > 0;
        frame.glow = std::max(frame.glow, draw.brightHalo);
    }
    if (frame.glow > 0) {
        for (auto& instance : frame.instances) {
            instance.halo /= frame.glow;
        }
        for (auto& draw : frame.draws3d) {
            draw.brightHalo /= frame.glow;
        }
    }
}

void CanvasRenderer::showSky()
{
    CanvasRect visible = intersect(clip, viewport);
    if (!sky || visible.width <= 0 || visible.height <= 0
        || std::ranges::any_of(skyDraws, [&](auto& draw) { return draw.clip == visible; })) {
        return;
    }
    imagesInUse.push_back(sky);
    auto& draw = skyDraws.emplace_back();
    draw.clip = visible;
    draw.sky = sky->textureIndex();
    draw.skyTurn = static_cast<float>(skyTurn);
    draw.isSky = true;
    draw.exposure = static_cast<float>(exposure);
    draw.brightHalo = hasGlow ? static_cast<float>(brightGlow) : 0.0f;

    // The sky is the same from everywhere. With the camera at 0, 0, 0, its numbers are precise.
    CameraParams centered = camera;
    centered.target = camera.target - camera.camera;
    centered.camera = {0, 0, 0};
    calcViewProjection(draw.viewProjection, centered);
    for (auto& column : draw.viewProjection) {
        column[2] = column[3]; // everything is as far away as possible
    }

    // One triangle that is larger than the view
    double upward = std::tan(camera.fov / 2);
    Vec3d up = centered.UpDir() * upward;
    Vec3d right = centered.RightDir() * (upward * frame.width / frame.height);
    Vec3d bottomLeft = centered.ForwardDir() - right - up;
    draw.firstVertex = static_cast<uint32_t>(frame.vertices3d.size());
    draw.vertexCount = 3;
    for (auto& corner : {bottomLeft, bottomLeft + right * 4, bottomLeft + up * 4}) {
        frame.vertices3d.push_back(Vertex3dUV{corner, Vec3d{0, 0, 0}, WHITE, Vec2f{0, 0}});
    }
}

void CanvasRenderer::insertSkies()
{
    if (skyDraws.empty()) { // nothing is in front of it
        clip = fullCanvas();
        viewport = fullCanvas();
        showSky();
    }
    if (skyDraws.empty()) {
        return;
    }
    CanvasInstance instance;
    mat4x4_identity(instance.model);
    for (auto& draw : skyDraws) {
        draw.firstInstance = static_cast<uint32_t>(frame.instances.size());
        draw.instanceCount = 1;
    }
    frame.instances.push_back(instance);
    frame.draws3d.insert(frame.draws3d.begin(), skyDraws.begin(), skyDraws.end());
}

// ------------------------------------------------------------------- draws

CanvasDraw3d* CanvasRenderer::startDraw3d(bool castsShadow, const MeshBox* box)
{
    CanvasRect visible = intersect(clip, viewport);
    if (visible.width <= 0 || visible.height <= 0) {
        return nullptr;
    }
    drawsCast.push_back(castsShadow);
    drawBoxes.push_back(box);
    auto& draw = frame.draws3d.emplace_back();
    draw.hasShadows = updateShadows();
    draw.draws2dBefore = static_cast<uint32_t>(frame.draws.size());
    draw.clip = visible;
    updateViewProjection();
    mat4x4_dup(draw.viewProjection, viewProjection);
    draw.cameraPosition = Vec3f{camera.camera};
    draw.lightPosition = lightPosition;
    draw.lightColor = lightColor;
    draw.exposure = static_cast<float>(exposure);
    draw.haze = static_cast<float>(haze);
    draw.hazeFall = static_cast<float>(hazeFall);
    draw.brightHalo = hasGlow ? static_cast<float>(brightGlow) : 0.0f;
    if (sky) {
        draw.sky = sky->textureIndex();
        draw.skyTurn = static_cast<float>(skyTurn);
        draw.skyLight = static_cast<float>(0.4 * skyLight); // so white in full light under a bright sky is just white
        if (imagesInUse.empty() || imagesInUse.back() != sky) {
            imagesInUse.push_back(sky);
        }
    }
    return &draw;
}

void CanvasRenderer::addInstance(size_t drawIndex, const CanvasInstance& instance)
{
    instancesAreSorted &= drawIndex + 1 == frame.draws3d.size();
    frame.instances.push_back(instance);
    instanceDraws.push_back(static_cast<uint32_t>(drawIndex));
    frame.draws3d[drawIndex].instanceCount++;
}

void CanvasRenderer::sortInstances()
{
    uint32_t next = 0;
    for (auto& draw : frame.draws3d) {
        draw.firstInstance = next;
        next += draw.instanceCount;
    }
    if (instancesAreSorted) {
        return;
    }
    sortedInstances.resize(frame.instances.size());
    for (auto& draw : frame.draws3d) {
        draw.instanceCount = 0; // counted again, to see where the next one goes
    }
    for (size_t i = 0; i < frame.instances.size(); i++) {
        auto& draw = frame.draws3d[instanceDraws[i]];
        sortedInstances[draw.firstInstance + draw.instanceCount] = frame.instances[i];
        draw.instanceCount++;
    }
    frame.instances.swap(sortedInstances);
}

void CanvasRenderer::sharedSettingsChanged3d()
{
    settingsChanged3d = true;
    shadowsChanged = true;
    occlusionChanged = true;
    firstWithSettings3d = frame.draws3d.size();
}

void CanvasRenderer::addVertices3d(std::span<const Vertex3dUV> vertices, bool isLines)
{
    showSky();
    bool isOpaque = std::ranges::none_of(vertices, [](auto& vertex) { return vertex.color.w < 1; });
    bool castsShadow = isOpaque && !isLines && updateShadows();
    bool isOccluded = isOpaque && !isLines && updateOcclusion();

    // Join the last draw if it can be the same one, which is much faster for many small shapes
    CanvasDraw3d* draw = frame.draws3d.empty() ? nullptr : &frame.draws3d.back();
    bool canJoin = draw && !settingsChanged3d && draw->mesh == NoMesh && draw->isLines == isLines
                   && draw->draws2dBefore == frame.draws.size() && drawsCast.back() == castsShadow && draw->hasOcclusion == isOccluded;
    if (!canJoin) {
        draw = startDraw3d(castsShadow);
        if (!draw) {
            return;
        }
        CanvasInstance instance;
        mat4x4_dup(instance.model, modelMatrix);
        addInstance(frame.draws3d.size() - 1, instance);
        draw->isLines = isLines;
        if (isLines) {
            draw->brightHalo = 0;
        }
        draw->hasOcclusion = isOccluded;
        draw->firstVertex = static_cast<uint32_t>(frame.vertices3d.size());
        settingsChanged3d = false;
    }
    frame.vertices3d.insert(frame.vertices3d.end(), vertices.begin(), vertices.end());
    draw->vertexCount += static_cast<uint32_t>(vertices.size());
    if (!isOpaque) {
        firstOpenDraw3d = frame.draws3d.size();
    }
}

void CanvasRenderer::line3d(Vec3d p1, Vec3d p2, Color c)
{
    const Vertex3dUV ends[] = {{p1, Vec3d{0, 0, 0}, c, Vec2f{0, 0}}, {p2, Vec3d{0, 0, 0}, c, Vec2f{0, 0}}};
    addVertices3d(ends, true);
}

void CanvasRenderer::polygon3d(const std::vector<Vec3d>& points, Color border, Color fill)
{
    if (fill.a > 0 && points.size() >= 3) {
        Vec3d normal = crossProduct(points[1] - points[0], points[2] - points[0]).unit();
        std::vector<Vertex3dUV> triangles;
        for (size_t i = 2; i < points.size(); i++) {
            for (auto& p : {points[0], points[i - 1], points[i]}) {
                triangles.push_back(Vertex3dUV{p, normal, fill, Vec2f{0, 0}});
            }
        }
        addVertices3d(triangles, false);
    }
    if (border.a > 0) {
        for (size_t i = 0; i < points.size(); i++) {
            line3d(points[i], points[(i + 1) % points.size()], border);
        }
    }
}

void CanvasRenderer::setModelMatrix(mat4x4& model)
{
    mat4x4_dup(modelMatrix, model);
    settingsChanged3d = true;
}

void CanvasRenderer::resetModelMatrix()
{
    mat4x4_identity(modelMatrix);
    settingsChanged3d = true;
}

void CanvasRenderer::setCameraParams(const CameraParams& params)
{
    drawDetailMarkers();
    camera = params;
    viewChanged = true;
    sharedSettingsChanged3d();
}

void CanvasRenderer::setCameraParams(Vec3d eye, Vec3d target, Vec3d up, double near, double far)
{
    drawDetailMarkers();
    camera.camera = eye;
    camera.target = target;
    camera.up = up;
    camera.near = near;
    camera.far = far;
    viewChanged = true;
    sharedSettingsChanged3d();
}

void CanvasRenderer::setLightParams(Vec3d pos, Color color)
{
    lightPosition = Vec3f{pos};
    lightColor = color;
    sharedSettingsChanged3d();
}

void CanvasRenderer::addLight(Vec3d pos, Color color, double distance)
{
    addSpotLight(pos, {0, 0, -1}, std::numbers::pi, color, distance);
}

void CanvasRenderer::addSpotLight(Vec3d pos, Vec3d direction, double angle, Color color, double distance)
{
    double length = direction.magnitude();
    bool   shines = distance > 0 && angle > 0 && length > 0; // also false for NaN
    // hypot, and so magnitude, can miss a NaN
    bool isFinite = std::isfinite(pos.x + pos.y + pos.z + direction.x + direction.y + direction.z + distance);
    if (!shines || !isFinite) {
        return;
    }
    CanvasLight light{Vec3f{pos}, static_cast<float>(distance), color.toRealVec3<Vec3f>(), -3, Vec3f{direction / length}, -2};
    if (angle < std::numbers::pi) { // otherwise no direction is outside of the cone
        constexpr double BrightPart = 0.8; // the rest of the cone makes its edge soft
        light.cosOuter = static_cast<float>(std::cos(angle));
        light.cosInner = std::max(static_cast<float>(std::cos(angle * BrightPart)), light.cosOuter + 1e-5f);
    }
    frame.lights.push_back(light);
}

CanvasInstance CanvasRenderer::instanceWith(const MeshLook& look, const CanvasMesh& mesh) const
{
    auto& maps = mesh.getMaps();
    CanvasInstance instance;
    instance.tint = look.tint;
    instance.glows = look.glows ? 1.0f : 0.0f;
    if (look.glows && hasGlow) {
        instance.halo = static_cast<float>(std::min(glow * zeroOrMore(look.glowAmount), MaxGlow));
    }
    if (look.roughness || look.metal || maps.roughness || maps.metal) {
        instance.roughness = zeroToOne(look.roughness.value_or(maps.roughness ? 1 : 0.5));
        instance.metal = zeroToOne(look.metal.value_or(maps.metal ? 1 : 0));
    }
    const bool hasWind = frame.wind.speed[0] != 0 || frame.wind.speed[1] != 0;
    if (hasWind && look.sway > 0 && mesh.getBoneCount() == 0) {
        const bool isPart = look.swayHeight > 0;
        auto& box = mesh.getBox();
        instance.swayBottom = isPart ? static_cast<float>(look.swayBottom) : box.center.y - box.halfSize.y;
        instance.swayHeight = isPart ? static_cast<float>(look.swayHeight) : 2 * box.halfSize.y;
        instance.sway = instance.swayHeight > 0 ? static_cast<float>(std::min(look.sway, MaxSway)) : 0.0f; // something flat can't bend
    }
    if (look.farPicture.isThis) {
        instance.cardRadius = static_cast<float>(look.farPicture.radius);
    }
    return instance;
}

std::optional<size_t> CanvasRenderer::drawFor(const StaticMesh& mesh, const CanvasMesh& canvasMesh, MeshId version, const MeshKind& kind)
{
    // Every copy can join the last draw. An opaque one can also join an earlier draw, unless
    // it would have to pass a see-through shape.
    auto& lastDrawOf = lastDraws[(kind.castsShadow || kind.isOccluded ? 1 : 0) + (kind.isFading ? 2 : 0)];
    auto last = lastDrawOf.find(version);
    size_t index = last == lastDrawOf.end() ? frame.draws3d.size() : last->second;
    bool canJoin = index < frame.draws3d.size() && index >= firstWithSettings3d
                   && frame.draws3d[index].draws2dBefore == frame.draws.size() && frame.draws3d[index].isCutOut == kind.isCutOut
                   && (index + 1 == frame.draws3d.size() || (kind.isOpaque && index >= firstOpenDraw3d));
    if (!canJoin) {
        auto* draw = startDraw3d(kind.castsShadow, canvasMesh.getBoneCount() == 0 ? &canvasMesh.getBox() : nullptr);
        if (!draw) {
            return {};
        }
        draw->mesh = version;
        draw->hasOcclusion = kind.isOccluded;
        draw->isCutOut = kind.isCutOut;
        draw->isFading = kind.isFading;
        if (auto* texture = canvasMesh.getTexture()) {
            draw->texture = texture->textureIndex();
        }
        auto idOf = [](const std::optional<Image>& map) { return map && map->img ? map->textureIndex() : NoTexture; };
        auto& maps = canvasMesh.getMaps();
        draw->maps = {idOf(maps.bumps), idOf(maps.roughness), idOf(maps.metal)};
        if (canvasMesh.hasLayers()) {
            std::ranges::transform(maps.layers, draw->maps.layers.begin(), idOf);
        }
        meshesInUse.push_back(mesh.internal);
        index = frame.draws3d.size() - 1;
        lastDrawOf[version] = static_cast<uint32_t>(index);
    }
    if (!kind.isOpaque) {
        firstOpenDraw3d = frame.draws3d.size();
    }
    return index;
}

void CanvasRenderer::drawMesh(const StaticMesh& mesh, const mat4x4& model, const MeshLook& look)
{
    auto& canvasMesh = canvasMeshOf(mesh);
    checkBones(mesh, look);
    showSky();
    CanvasInstance instance = instanceWith(look, canvasMesh);
    mat4x4_dup(instance.model, model);

    MeshKind kind{.isOpaque = look.tint.a == 255 && canvasMesh.isOpaque(), .castsShadow = false, .isOccluded = false, .isCutOut = false};
    kind.isCutOut = kind.isOpaque && canvasMesh.isCutOut();
    instance.cutOut = kind.isCutOut ? static_cast<float>(canvasMesh.getMaps().cutOut) : 0.0f;
    kind.castsShadow = kind.isOpaque && !look.glows && updateShadows();
    auto& shadows = frame.shadows;
    std::optional<MeshBox> box = canvasMesh.boxWith(look.bones);
    MeshId version = versionToDraw(canvasMesh, box, model); // its shadow has the same one
    if (canvasMesh.changesSmoothly()) {
        instance.toNextShape = toNextShape(canvasMesh, version, model);
    }
    if (box) {
        box = swayingBox(*box, frame.wind, instance);
    }
    if (box && !canSee(*box, model)) {
        if (kind.castsShadow && (shadows.numViews == 6 || isInView(*box, model, shadows.lightViews[2], {}))) {
            addBones(instance, look.bones, box);
            hiddenCopies(mesh, canvasMesh, version).push_back(instance);
        }
        return;
    }
    kind.isOccluded = kind.isOpaque && !look.glows && updateOcclusion();

    if (auto index = drawFor(mesh, canvasMesh, version, kind)) {
        addBones(instance, look.bones, kind.castsShadow ? box : std::nullopt);
        frame.draws3d[*index].hasHalo |= instance.halo > 0;
        frame.glow = std::max(frame.glow, instance.halo);
        addInstance(*index, instance);
        addDetailMarker(canvasMesh, version, instance);
    }
}

void CanvasRenderer::drawCopies(const StaticMesh& mesh, std::span<const MeshCopy> copies, std::span<const CopiesArea> areas, const MeshLook& look)
{
    auto& canvasMesh = canvasMeshOf(mesh);
    checkBones(mesh, look);
    showSky();
    CanvasInstance instance = instanceWith(look, canvasMesh);

    // With this many triangles, a frame with the full mesh takes longer than making the simpler ones
    constexpr uint64_t ManyTriangles = 5'000'000;
    if (static_cast<uint64_t>(canvasMesh.getIndexCount()) / 3 * copies.size() > ManyTriangles) {
        canvasMesh.finishSimplifying();
    }

    bool hasBones = false; // all of the copies share them
    std::optional<MeshBox> meshBox = canvasMesh.boxWith(look.bones);
    mat4x4 inWorld;        // the areas already are
    mat4x4_identity(inWorld);
    const float moreAround = meshBox ? swayingBox(*meshBox, frame.wind, instance).halfSize.x - meshBox->halfSize.x : 0; // for the wind

    // The nearest solid ones come first, because the graphics card can skip the pixels that they
    // hide. See-through ones look better from far to near.
    areasToDraw.clear();
    const Vec3f eye{camera.camera};
    size_t first = 0;
    for (size_t i = 0; i < areas.size(); i++) {
        const auto& area = areas[i];
        if (area.numCopies > copies.size() - first) {
            throw std::logic_error("drawCopies: the areas have more copies than there are");
        }
        float x = area.center.x - eye.x;
        float y = area.center.y - eye.y;
        float z = area.center.z - eye.z;
        float distance = x * x + y * y + z * z;
        areasToDraw.push_back({area.isOpaque && canvasMesh.isOpaque() ? distance : -distance, i, first});
        first += area.numCopies;
    }
    std::ranges::sort(areasToDraw, {}, &AreaToDraw::order);

    for (const auto& toDraw : areasToDraw) {
        const auto& area = areas[toDraw.area];
        auto inArea = copies.subspan(toDraw.firstCopy, area.numCopies);
        if (leavesOutAll(look.farPicture, area)) {
            continue;
        }

        MeshKind kind{.isOpaque = area.isOpaque && canvasMesh.isOpaque(), .castsShadow = false, .isOccluded = false, .isCutOut = false};
        kind.isCutOut = kind.isOpaque && canvasMesh.isCutOut();
        instance.cutOut = kind.isCutOut ? static_cast<float>(canvasMesh.getMaps().cutOut) : 0.0f;
        kind.castsShadow = kind.isOpaque && !look.glows && updateShadows();
        auto& shadows = frame.shadows;
        const float more = moreAround * area.largestScale;
        const MeshBox box{area.center, {area.halfSize.x + more, area.halfSize.y + more, area.halfSize.z + more}};
        bool isHidden = !canSee(box, inWorld);
        if (inArea.empty() || (isHidden && !(kind.castsShadow && (shadows.numViews == 6 || isInView(box, inWorld, shadows.lightViews[2], {}))))) {
            continue;
        }
        if (!hasBones) {
            addBones(instance, look.bones, kind.castsShadow ? meshBox : std::nullopt);
            hasBones = true;
        }
        if (!isHidden) {
            kind.isOccluded = kind.isOpaque && !look.glows && updateOcclusion();
        }
        const bool canBeFar = look.farPicture.radius > 0;
        // A smooth change ends where that copy gets its next version, which isn't the same for the whole area
        auto sameVersion = canBeFar || canvasMesh.changesSmoothly() ? std::nullopt : versionToDraw(canvasMesh, area);
        if (sameVersion) {
            addCopies(mesh, canvasMesh, *sameVersion, inArea, instance, kind, isHidden);
            continue;
        }
        // Which one to draw, and its fade if that isn't the same for all copies in a draw
        auto versionOf = [&](const MeshCopy& copy) -> std::pair<MeshId, float> {
            auto& m = copy.modelMatrix;
            float fade = 0;
            if (canBeFar) {
                // The same for all meshes of a model, or a tree could lose only its leaves
                const float distance = std::hypot(m[3][0] - eye.x, m[3][1] - eye.y, m[3][2] - eye.z);
                const float part = farPicturePart(look.farPicture, distance, std::hypot(m[1][0], m[1][1], m[1][2]));
                if (part == (look.farPicture.isThis ? 0.0f : 1.0f)) {
                    return {NoMesh, 0.0f};
                }
                fade = look.farPicture.isThis ? part - 1 : part;
            }
            return {versionToDraw(canvasMesh, meshBox, m), kind.isOpaque && backend.hasCutOuts() ? fade : 0.0f};
        };
        // Those with the same version are often next to each other
        size_t numBefore = 0;
        auto version = versionOf(inArea.front());
        for (size_t i = 1; i <= inArea.size(); i++) {
            auto next = i < inArea.size() ? versionOf(inArea[i]) : std::pair{NoMesh, 0.0f};
            if (next != version || i == inArea.size()) {
                if (version.first != NoMesh) {
                    instance.fade = version.second;
                    addCopies(mesh, canvasMesh, version.first, inArea.subspan(numBefore, i - numBefore), instance, kind, isHidden);
                }
                numBefore = i;
                version = next;
            }
        }
    }
}

void CanvasRenderer::addCopies(const StaticMesh& mesh, CanvasMesh& canvasMesh, MeshId version, std::span<const MeshCopy> copies,
                               CanvasInstance instance, MeshKind kind, bool isHidden)
{
    if (instance.fade != 0) {
        kind.isFading = true;
        if (!kind.isCutOut) { // solid, such as the trunk of a tree
            kind.isCutOut = true;
            instance.cutOut = -1;
        }
    }
    std::vector<CanvasInstance>* instances = &frame.instances;
    if (isHidden) {
        instances = &hiddenCopies(mesh, canvasMesh, version);
    }
    else {
        auto index = drawFor(mesh, canvasMesh, version, kind);
        if (!index) {
            return;
        }
        auto& draw = frame.draws3d[*index];
        draw.hasHalo |= instance.halo > 0;
        frame.glow = std::max(frame.glow, instance.halo);
        instancesAreSorted &= *index + 1 == frame.draws3d.size();
        draw.instanceCount += static_cast<uint32_t>(copies.size());
        instanceDraws.insert(instanceDraws.end(), copies.size(), static_cast<uint32_t>(*index));
    }
    for (const auto& copy : copies) {
        mat4x4_dup(instance.model, copy.modelMatrix);
        instance.tint = copy.tint;
        if (canvasMesh.changesSmoothly()) {
            instance.toNextShape = toNextShape(canvasMesh, version, copy.modelMatrix);
        }
        instances->push_back(instance);
        if (!isHidden) {
            addDetailMarker(canvasMesh, version, instance);
        }
    }
}

void CanvasRenderer::addDetailMarker(CanvasMesh& mesh, MeshId version, const CanvasInstance& instance)
{
    const bool isFarPicture = instance.cardRadius > 0;
    const bool isMoreThanHalf = isFarPicture ? instance.fade >= -0.5f : instance.fade < 0.5f;
    if (showsDetail && isMoreThanHalf && (isFarPicture || mesh.hasSimplerVersions())) {
        detailMarkers.add(mesh.getBox(), instance.model, isFarPicture ? DetailMarkers::FarPicture : mesh.versionNumber(version));
    }
}

// They are 3D, so what is in front hides them. But what the program draws in 2D after the models covers them.
void CanvasRenderer::drawDetailMarkers()
{
    if (detailMarkers.isEmpty()) {
        return;
    }
    updateViewProjection();
    const auto triangles = detailMarkers.takeTriangles(camera.camera, camera.target, camera.up, pixelsPerUnit);
    const auto numBefore = frame.draws3d.back().draws2dBefore;
    const auto oldClip = clip;
    clip = fullCanvas();
    if (auto* draw = startDraw3d(false)) {
        draw->draws2dBefore = numBefore;
        draw->firstVertex = static_cast<uint32_t>(frame.vertices3d.size());
        draw->vertexCount = static_cast<uint32_t>(triangles.size());
        draw->hasShadows = false;
        draw->exposure = 0; // the colors stay as they are
        draw->haze = 0;
        draw->brightHalo = 0;
        frame.vertices3d.insert(frame.vertices3d.end(), triangles.begin(), triangles.end());
        CanvasInstance instance;
        mat4x4_identity(instance.model);
        instance.glows = 1;
        addInstance(frame.draws3d.size() - 1, instance);
        settingsChanged3d = true;
    }
    clip = oldClip;
}

// ---------------------------------------------------------- triangle writer

class CanvasRenderer::TriangleWriter : public ITriWriter<Vertex3dUV> {
private:
    CanvasRenderer&         canvas;
    std::vector<Vertex3dUV> vertices;

public:
    TriangleWriter(CanvasRenderer& canvas, uint32_t triCount) : canvas{canvas} { vertices.reserve(size_t{triCount} * 3); }

    void push(const Vertex3dUV& v) override { vertices.push_back(v); }
    void push(const Vertex3dUV& v1, const Vertex3dUV& v2) override { vertices.insert(vertices.end(), {v1, v2}); }
    void push(const Vertex3dUV& v1, const Vertex3dUV& v2, const Vertex3dUV& v3) override
    {
        vertices.insert(vertices.end(), {v1, v2, v3});
    }

    void finish() override
    {
        vertices.resize(vertices.size() / 3 * 3); // an unfinished triangle would mix up later ones
        if (!vertices.empty()) {
            canvas.addVertices3d(vertices, false);
        }
        vertices.clear();
    }
};

std::unique_ptr<ITriWriter<Vertex3dUV>> CanvasRenderer::getTriangleWriter(uint32_t triCount)
{
    return std::make_unique<TriangleWriter>(*this, triCount);
}

} // namespace mssm
