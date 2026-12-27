// The 3D half of CanvasRenderer

#include "canvasrenderer.h"

#include <algorithm>
#include <cmath>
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

} // namespace

void CanvasRenderer::calcViewProjection(mat4x4& result) const
{
    const vec3 eye = {static_cast<float>(camera.camera.x), static_cast<float>(camera.camera.y), static_cast<float>(camera.camera.z)};
    const vec3 target = {static_cast<float>(camera.target.x), static_cast<float>(camera.target.y), static_cast<float>(camera.target.z)};
    const vec3 up = {static_cast<float>(camera.up.x), static_cast<float>(camera.up.y), static_cast<float>(camera.up.z)};
    mat4x4 view;
    mat4x4_look_at(view, eye, target, up);

    mat4x4 projection;
    perspective(projection, camera.fov, static_cast<double>(frame.width) / frame.height, camera.near, camera.far);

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
        calcViewProjection(viewProjection);
        viewChanged = false;
    }
}

bool CanvasRenderer::canSee(const MeshBox& box, const mat4x4& model)
{
    updateViewProjection();
    mat4x4 toScreen;
    mat4x4_mul(toScreen, viewProjection, model);

    // The part of the screen that shows, from -1 to 1. It's 1 larger on each side, because the
    // back end rounds it to whole pixels.
    CanvasRect visible = intersect(clip, viewport);
    float left = 2.0f * (visible.x - 1) / frame.width - 1;
    float right = 2.0f * (visible.x + visible.width + 1) / frame.width - 1;
    float top = 1 - 2.0f * (visible.y - 1) / frame.height;
    float bottom = 1 - 2.0f * (visible.y + visible.height + 1) / frame.height;

    // A point x, y, z, w on the screen is on the inner side of an edge if these add up to 0 or
    // more, after multiplying. For example, x / w >= left is the same as x - left * w >= 0.
    const vec4 edges[] = {
        {1, 0, 0, -left}, {-1, 0, 0, right}, {0, 1, 0, -bottom}, {0, -1, 0, top}, {0, 0, 1, 0}, {0, 0, -1, 1},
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

CanvasDraw3d* CanvasRenderer::startDraw3d()
{
    CanvasRect visible = intersect(clip, viewport);
    if (visible.width <= 0 || visible.height <= 0) {
        return nullptr;
    }
    auto& draw = frame.draws3d.emplace_back();
    draw.draws2dBefore = static_cast<uint32_t>(frame.draws.size());
    draw.clip = visible;
    updateViewProjection();
    mat4x4_dup(draw.viewProjection, viewProjection);
    draw.cameraPosition = Vec3f{camera.camera};
    draw.lightPosition = lightPosition;
    draw.lightColor = lightColor;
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
    firstWithSettings3d = frame.draws3d.size();
}

void CanvasRenderer::addVertices3d(std::span<const Vertex3dUV> vertices, bool isLines)
{
    // Join the last draw if it can be the same one, which is much faster for many small shapes
    CanvasDraw3d* draw = frame.draws3d.empty() ? nullptr : &frame.draws3d.back();
    bool canJoin = draw && !settingsChanged3d && draw->mesh == NoMesh && draw->isLines == isLines
                   && draw->draws2dBefore == frame.draws.size();
    if (!canJoin) {
        draw = startDraw3d();
        if (!draw) {
            return;
        }
        CanvasInstance instance;
        mat4x4_dup(instance.model, modelMatrix);
        addInstance(frame.draws3d.size() - 1, instance);
        draw->isLines = isLines;
        draw->firstVertex = static_cast<uint32_t>(frame.vertices3d.size());
        settingsChanged3d = false;
    }
    frame.vertices3d.insert(frame.vertices3d.end(), vertices.begin(), vertices.end());
    draw->vertexCount += static_cast<uint32_t>(vertices.size());
    if (std::ranges::any_of(vertices, [](auto& vertex) { return vertex.color.w < 1; })) {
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
    camera = params;
    viewChanged = true;
    sharedSettingsChanged3d();
}

void CanvasRenderer::setCameraParams(Vec3d eye, Vec3d target, Vec3d up, double near, double far)
{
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

void CanvasRenderer::drawMesh(const StaticMesh& mesh, const mat4x4& model, const MeshLook& look)
{
    auto* canvasMesh = dynamic_cast<const CanvasMesh*>(mesh.internal.get());
    if (!canvasMesh) {
        throw std::logic_error("This mesh was made for a different graphics back end");
    }
    checkBones(mesh, look);
    if (canvasMesh->getBoneCount() == 0 && !canSee(canvasMesh->getBox(), model)) {
        return;
    }

    // Every copy can join the last draw. An opaque one can also join an earlier draw, unless
    // it would have to pass a see-through shape.
    bool isOpaque = look.tint.a == 255 && canvasMesh->isOpaque();
    auto last = lastDraws.find(canvasMesh->id());
    size_t index = last == lastDraws.end() ? frame.draws3d.size() : last->second;
    bool canJoin = index < frame.draws3d.size() && index >= firstWithSettings3d
                   && frame.draws3d[index].draws2dBefore == frame.draws.size()
                   && (index + 1 == frame.draws3d.size() || (isOpaque && index >= firstOpenDraw3d));
    if (!canJoin) {
        auto* draw = startDraw3d();
        if (!draw) {
            return;
        }
        draw->mesh = canvasMesh->id();
        if (auto* texture = canvasMesh->getTexture()) {
            draw->texture = texture->textureIndex();
        }
        meshesInUse.push_back(mesh.internal);
        index = frame.draws3d.size() - 1;
        lastDraws[canvasMesh->id()] = static_cast<uint32_t>(index);
    }

    CanvasInstance instance;
    mat4x4_dup(instance.model, model);
    instance.tint = look.tint;
    instance.glows = look.glows ? 1.0f : 0.0f;
    instance.firstBone = static_cast<uint32_t>(frame.bones.size());
    frame.bones.insert(frame.bones.end(), look.bones.begin(), look.bones.end());
    addInstance(index, instance);
    if (!isOpaque) {
        firstOpenDraw3d = frame.draws3d.size();
    }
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
