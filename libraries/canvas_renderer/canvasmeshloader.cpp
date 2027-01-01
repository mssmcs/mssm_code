#include "canvasmeshloader.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace mssm {

namespace {

// The graphics card draws smaller meshes so fast that simpler versions wouldn't help
constexpr size_t MinTrianglesToSimplify = 200;

const Vertex3dUV& corner(const Vertex3dUV& vertex) { return vertex; }
const Vertex3dUV& corner(const SkinnedVertex& vertex) { return vertex.corner; }

// Grows to fit everything that's added
struct GrowingBox {
    Vec3f low{};
    Vec3f high{};
    bool  isEmpty{true};

    void add(const Vec3f& from, const Vec3f& to)
    {
        low = isEmpty ? from : Vec3f{std::min(low.x, from.x), std::min(low.y, from.y), std::min(low.z, from.z)};
        high = isEmpty ? to : Vec3f{std::max(high.x, to.x), std::max(high.y, to.y), std::max(high.z, to.z)};
        isEmpty = false;
    }

    MeshBox toMeshBox() const
    {
        return {{(low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2},
                {(high.x - low.x) / 2, (high.y - low.y) / 2, (high.z - low.z) / 2}};
    }
};

template <typename TVertex>
MeshBox findBox(const std::vector<TVertex>& vertices)
{
    GrowingBox box;
    for (auto& vertex : vertices) {
        box.add(corner(vertex).pos, corner(vertex).pos);
    }
    return box.toMeshBox();
}

// Whether a vertex is always somewhere between the places where its bones would put it
bool isBetweenBones(const SkinnedVertex& vertex)
{
    float total = 0;
    for (float weight : vertex.weights) {
        total += weight;
    }
    return std::abs(total - 1) < 0.001f && std::ranges::all_of(vertex.weights, [](float weight) { return weight >= 0; });
}

// One for each bone, and empty for those that move nothing
std::vector<GrowingBox> findBoneBoxes(const std::vector<Vertex3dUV>& /*vertices*/) { return {}; }

std::vector<GrowingBox> findBoneBoxes(const std::vector<SkinnedVertex>& vertices)
{
    if (!std::ranges::all_of(vertices, isBetweenBones)) {
        return {};
    }
    std::vector<GrowingBox> boxes(countBones(vertices));
    for (auto& vertex : vertices) {
        for (size_t i = 0; i < vertex.bones.size(); i++) {
            if (vertex.weights[i] > 0) {
                boxes[vertex.bones[i]].add(vertex.corner.pos, vertex.corner.pos);
            }
        }
    }
    return boxes;
}

// Without the triangles that are the back of the one before them. Files have those for both sides to
// show, but both sides of a cut-out show anyway.
template <typename TVertex>
std::vector<uint32_t> withoutBacks(const std::vector<TVertex>& vertices, const std::vector<uint32_t>& indices)
{
    auto isSame = [&](size_t a, size_t b) {
        const Vec3f& first = corner(vertices[indices[a]]).pos;
        const Vec3f& second = corner(vertices[indices[b]]).pos;
        return first.x == second.x && first.y == second.y && first.z == second.z;
    };
    std::vector<uint32_t> fronts;
    fronts.reserve(indices.size());
    for (size_t i = 0; i < indices.size(); i += 3) {
        fronts.insert(fronts.end(), &indices[i], &indices[i] + 3);
        if (i + 3 < indices.size() && isSame(i, i + 3) && isSame(i + 1, i + 5) && isSame(i + 2, i + 4)) {
            i += 3;
        }
    }
    return fronts;
}

} // namespace

template <typename TVertex>
CanvasMesh::CanvasMesh(CanvasBackend& backend, MeshSimplifier& simplifier, const TriangularMesh<TVertex>& triMesh, std::optional<Image> texture, const SurfaceMaps& maps)
    : weakBackend{backend.weak()}, indexCount{static_cast<uint32_t>(triMesh.indices.size())}, boneCount{countBones(triMesh.vertices)}, texture{std::move(texture)}, maps{maps}
{
    if (triMesh.indices.empty() || triMesh.indices.size() % 3 != 0) {
        throw std::runtime_error("A mesh needs 3 indices for each triangle, and at least one triangle");
    }
    for (auto index : triMesh.indices) {
        if (index >= triMesh.vertices.size()) {
            throw std::runtime_error("A mesh has an index with no vertex");
        }
    }
    box = findBox(triMesh.vertices);
    auto growing = findBoneBoxes(triMesh.vertices);
    for (uint32_t bone = 0; bone < growing.size(); bone++) {
        if (!growing[bone].isEmpty) {
            boneBoxes.push_back({bone, growing[bone].toMeshBox()});
        }
    }
    hasOpaqueColors = std::ranges::all_of(triMesh.vertices, [](auto& vertex) { return corner(vertex).color.w >= 1; });
    canBeCutOut = backend.hasCutOuts();
    canHaveLayers = backend.hasLayers();
    const std::vector<uint32_t> indices = isCutOut() ? withoutBacks(triMesh.vertices, triMesh.indices) : triMesh.indices;
    indexCount = static_cast<uint32_t>(indices.size());
    mesh = backend.createMesh(triMesh.vertices, indices);

    if (indices.size() / 3 >= MinTrianglesToSimplify) {
        std::vector<Vertex3dUV> corners;
        corners.reserve(triMesh.vertices.size());
        for (auto& vertex : triMesh.vertices) {
            corners.push_back(corner(vertex));
        }
        simplifying = std::make_shared<MeshSimplifier::Job>(std::move(corners), indices, isCutOut() && boneCount == 0);
        simplifier.add(simplifying);
    }
}

CanvasMesh::~CanvasMesh()
{
    if (auto backend = weakBackend.lock()) {
        backend->destroyMesh(mesh);
        for (auto& version : simplerVersions) {
            backend->destroyMesh(version.mesh);
        }
    }
}

void CanvasMesh::takeSimplerVersions()
{
    if (auto backend = weakBackend.lock()) {
        MeshId before = mesh;
        for (auto& version : simplifying->versions()) {
            // Bones can bend it where it has fewer triangles, which isn't in the error
            float error = boneCount > 0 ? 2 * version.error : version.error;
            MeshId id = version.vertices.empty() ? backend->createSimplerMesh(mesh, version.indices) : backend->createMesh(version.vertices, version.indices);
            const bool isSmooth = !version.versionBefore.empty();
            if (isSmooth) {
                backend->setNextShape(before, version.versionBefore);
            }
            simplerVersions.push_back({id, error, isSmooth});
            before = id;
        }
    }
    simplifying.reset();
}

MeshId CanvasMesh::idWithin(float maxError) const
{
    MeshId best = mesh;
    for (auto& version : simplerVersions) {
        if (version.error > maxError) {
            break;
        }
        best = version.mesh;
    }
    return best;
}

float CanvasMesh::toNextShape(MeshId version, float maxError) const
{
    const auto next = static_cast<size_t>(versionNumber(version));
    if (next >= simplerVersions.size() || !simplerVersions[next].isSmooth) {
        return 0;
    }
    // It starts at half of the distance at which the next version takes over
    const float end = simplerVersions[next].error;
    const float start = std::max(end / 2, next > 0 ? simplerVersions[next - 1].error : 0);
    return end > start ? std::clamp((maxError - start) / (end - start), 0.0f, 1.0f) : 0.0f;
}

int CanvasMesh::versionNumber(MeshId version) const
{
    for (size_t i = 0; i < simplerVersions.size(); i++) {
        if (simplerVersions[i].mesh == version) {
            return static_cast<int>(i) + 1;
        }
    }
    return 0;
}

std::optional<MeshBox> CanvasMesh::boxWith(std::span<const BoneMatrix> bones) const
{
    if (boneCount == 0) {
        return box;
    }
    if (boneBoxes.empty()) {
        return std::nullopt;
    }
    // Every vertex is between the places where its bones would put it, so a box around all of
    // the moved boxes has the vertices in it too
    GrowingBox all;
    for (auto& [bone, unmoved] : boneBoxes) {
        const BoneMatrix& m = bones[bone];
        const Vec3f& c = unmoved.center;
        const Vec3f& h = unmoved.halfSize;
        auto center = [&](int axis) { return m[axis] * c.x + m[4 + axis] * c.y + m[8 + axis] * c.z + m[12 + axis]; };
        auto half = [&](int axis) { return std::abs(m[axis]) * h.x + std::abs(m[4 + axis]) * h.y + std::abs(m[8 + axis]) * h.z; };
        const Vec3f middle{center(0), center(1), center(2)};
        const Vec3f size{half(0), half(1), half(2)};
        all.add({middle.x - size.x, middle.y - size.y, middle.z - size.z}, {middle.x + size.x, middle.y + size.y, middle.z + size.z});
    }
    return all.toMeshBox();
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<Vertex3dUV>& triMesh)
{
    return std::make_shared<CanvasMesh>(backend, simplifier, triMesh, std::nullopt, SurfaceMaps{});
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<Vertex3dUV>& triMesh, const Image& texture, const SurfaceMaps& maps)
{
    if (!texture.img) {
        return createMesh(triMesh);
    }
    if (maps.hasLayers() && !backend.hasLayers()) {
        // Without them, the corners don't have a color
        auto white = triMesh;
        for (auto& vertex : white.vertices) {
            vertex.color = Vec4f{1.0f, 1.0f, 1.0f, vertex.color.w};
        }
        return std::make_shared<CanvasMesh>(backend, simplifier, white, texture, maps);
    }
    return std::make_shared<CanvasMesh>(backend, simplifier, triMesh, texture, maps);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<SkinnedVertex>& triMesh, const Image& texture, const SurfaceMaps& maps)
{
    return std::make_shared<CanvasMesh>(backend, simplifier, triMesh, texture, maps);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::loadMesh(const std::string& /*filepath*/)
{
    throw std::runtime_error("Loading a mesh by its file name isn't implemented yet. Use loadTriangularMesh() and pass in the result.");
}

} // namespace mssm
