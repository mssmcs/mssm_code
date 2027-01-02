#include "meshsimplifier.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <new>
#include <numeric>
#include <utility>

#include "meshoptimizer.h"

namespace mssm {

namespace {

// Which vertices are connected by triangles, or are at the same place. Each piece of the mesh has a
// number, which is that of one of its vertices.
class Pieces {
    std::vector<uint32_t> next; // closer to the vertex with the piece's number, or that vertex itself

public:
    // samePicturePlace: whether vertices at the same place also have to be at the same place in the picture.
    // Leaves can touch each other, but then they show different parts of it.
    Pieces(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices, bool samePicturePlace) : next(vertices.size())
    {
        const meshopt_Stream  streams[] = {{&vertices.front().pos, sizeof(Vec3f), sizeof(Vertex3dUV)}, {&vertices.front().uv, sizeof(Vec2f), sizeof(Vertex3dUV)}};
        std::vector<uint32_t> together(vertices.size());
        std::vector<uint32_t> firstOf(meshopt_generateVertexRemapMulti(together.data(), indices.data(), indices.size(), vertices.size(), streams, samePicturePlace ? 2 : 1), UINT32_MAX);
        std::iota(next.begin(), next.end(), 0);
        for (uint32_t i = 0; i < next.size(); i++) {
            if (together[i] != UINT32_MAX) { // no triangle uses those
                auto& first = firstOf[together[i]];
                first = std::min(first, i);
                next[i] = first;
            }
        }
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            next[of(indices[i])] = of(indices[i + 1]);
            next[of(indices[i + 1])] = of(indices[i + 2]);
        }
    }

    uint32_t of(uint32_t vertex)
    {
        while (next[vertex] != vertex) {
            next[vertex] = next[next[vertex]];
            vertex = next[vertex];
        }
        return vertex;
    }

    size_t count(const std::vector<uint32_t>& indices)
    {
        std::vector<bool> isKnown(next.size());
        size_t            number = 0;
        for (uint32_t index : indices) {
            uint32_t piece = of(index);
            number += isKnown[piece] ? 0 : 1;
            isKnown[piece] = true;
        }
        return number;
    }
};

struct Box {
    float    low[3]{INFINITY, INFINITY, INFINITY};
    float    high[3]{-INFINITY, -INFINITY, -INFINITY};
    uint32_t numTriangles{0};

    void add(const Vec3f& p)
    {
        const float place[] = {p.x, p.y, p.z};
        for (int axis = 0; axis < 3; axis++) {
            low[axis] = std::min(low[axis], place[axis]);
            high[axis] = std::max(high[axis], place[axis]);
        }
    }
    float center(int axis) const { return (low[axis] + high[axis]) / 2; }
    float size() const { return std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]); }
};

float sizeOf(const std::vector<Vertex3dUV>& vertices)
{
    return meshopt_simplifyScale(&vertices.front().pos.x, vertices.size(), sizeof(Vertex3dUV));
}

// The error is how far the surface can move, as a part of the mesh's size
SimplerMesh simplifyTo(float maxError, unsigned int options, const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices, float normalWeight = 0.3f)
{
    // The normals, places in the picture and colors count too, so shiny spots and pictures stay
    // about the same. These say how much.
    const std::array weights{normalWeight, normalWeight, normalWeight, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f};
    static_assert(offsetof(Vertex3dUV, uv) == offsetof(Vertex3dUV, normal) + 3 * sizeof(float));
    static_assert(offsetof(Vertex3dUV, color) == offsetof(Vertex3dUV, normal) + 5 * sizeof(float));

    SimplerMesh version;
    version.indices.resize(indices.size());
    float error = 0;
    size_t num = meshopt_simplifyWithAttributes(version.indices.data(), indices.data(), indices.size(),
                                                &vertices.front().pos.x, vertices.size(), sizeof(Vertex3dUV), &vertices.front().normal.x, sizeof(Vertex3dUV),
                                                weights.data(), weights.size(), nullptr, 0, maxError, options, &error);
    version.indices.resize(num);
    version.indices.shrink_to_fit();
    version.error = error * sizeOf(vertices);
    return version;
}

// Only the rough shape, for when it's just a few pixels large. This works even where the triangles aren't
// connected, such as where a trunk's picture starts again, and can join things that are close to each other.
SimplerMesh simplifyRoughlyTo(float maxError, const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    SimplerMesh version;
    version.indices.resize(indices.size());
    float error = 0;
    version.indices.resize(meshopt_simplifySloppy(version.indices.data(), indices.data(), indices.size(), &vertices.front().pos.x, vertices.size(),
                                                  sizeof(Vertex3dUV), 0, maxError, &error));
    version.indices.shrink_to_fit();
    version.error = error * sizeOf(vertices);
    return version;
}

// Another version means another draw, so it has to be worth it
bool addIfSimpler(std::vector<SimplerMesh>& versions, SimplerMesh version, size_t numInFull)
{
    size_t numBefore = versions.empty() ? numInFull : versions.back().indices.size();
    if (!version.indices.empty() && version.indices.size() <= numBefore * 3 / 4) {
        if (!versions.empty()) {
            version.error = std::max(version.error, versions.back().error);
        }
        versions.push_back(std::move(version));
        return true;
    }
    return false;
}

} // namespace

std::vector<SimplerMesh> simplify(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    std::vector<SimplerMesh> versions;
    constexpr size_t         ManyPieces = 20;
    if (Pieces(vertices, indices, false).count(indices) < ManyPieces) {
        for (float maxError : {0.005f, 0.015f, 0.05f}) {
            // LockBorder leaves the outer edges alone, so there are no gaps between tiles of a landscape
            addIfSimpler(versions, simplifyTo(maxError, meshopt_SimplifyLockBorder, vertices, indices), indices.size());
        }
        return versions;
    }

    // Something with many pieces isn't a landscape, but often a trunk with branches. Prune also leaves out
    // pieces that are too small to see. Branches are thin and round, so they only get simpler if their
    // normals count less.
    for (float maxError : {0.002f, 0.005f, 0.015f}) {
        addIfSimpler(versions, simplifyTo(maxError, meshopt_SimplifyPrune, vertices, indices, 0.1f), indices.size());
    }
    for (float maxError : {0.03f, 0.05f, 0.1f}) {
        addIfSimpler(versions, simplifyRoughlyTo(maxError, vertices, indices), indices.size());
    }
    return versions;
}

std::vector<SimplerMesh> simplifyLeaves(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    // How many leaves are left, and the error in leaf sizes. With the canvas's half pixel, a leaf is
    // about 21, 8, 4 and 2 pixels large when the next version takes over.
    struct Step {
        float part;
        float error;
    };
    constexpr std::array Steps{Step{0.4f, 0.024f}, Step{0.15f, 0.06f}, Step{0.05f, 0.14f}, Step{0.02f, 0.3f}};
    constexpr size_t     ManyLeaves = 50;
    constexpr uint32_t   MostTrianglesInLeaf = 32;

    Pieces           pieces(vertices, indices, true);
    std::vector<Box> boxes(vertices.size()); // around each piece, at its number
    Box              whole;
    for (size_t i = 0; i < indices.size(); i++) {
        auto& box = boxes[pieces.of(indices[i])];
        box.add(vertices[indices[i]].pos);
        box.numTriangles += i % 3 == 0 ? 1 : 0;
        whole.add(vertices[indices[i]].pos);
    }
    auto isLeaf = [&](const Box& box) { return box.numTriangles > 0 && box.numTriangles <= MostTrianglesInLeaf && box.size() < whole.size() / 4; };

    float                 sizeOfAll = 0;
    uint32_t              numLeaves = 0;
    std::vector<uint32_t> leafNumber(boxes.size()); // those next to each other usually are on the same branch
    for (size_t i = 0; i < boxes.size(); i++) {
        if (isLeaf(boxes[i])) {
            sizeOfAll += boxes[i].size();
            leafNumber[i] = numLeaves++;
        }
    }
    if (numLeaves < ManyLeaves || sizeOfAll <= 0) {
        return simplify(vertices, indices);
    }
    const float leafSize = sizeOfAll / static_cast<float>(numLeaves) / std::sqrt(2.0f); // the side of a square one

    std::vector<uint32_t> leaves;
    std::vector<uint32_t> others; // the trunk, if it's in the same mesh
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        auto& kind = isLeaf(boxes[pieces.of(indices[i])]) ? leaves : others;
        kind.insert(kind.end(), indices.begin() + static_cast<std::ptrdiff_t>(i), indices.begin() + static_cast<std::ptrdiff_t>(i) + 3);
    }

    // The numbers times the golden ratio are spread evenly, so every branch keeps some of its leaves. It's
    // always the same, and each version has some of those from the version before.
    auto isLeft = [&](uint32_t piece, float part) { return static_cast<float>(leafNumber[piece] * 2654435761u >> 8) < part * 0x1000000; };

    // Leaves that are left get larger around their middle, by how many are gone. They move inward if they
    // would stick out of the box around the mesh.
    auto placeIn = [&](uint32_t piece, float part, const Vec3f& pos) {
        const float larger = std::pow(part, -0.45f); // almost as much area as before
        const auto& box = boxes[piece];
        auto        grown = [&](int axis, float place) {
            float half = (box.high[axis] - box.low[axis]) / 2 * larger;
            float low = whole.low[axis] + half;
            float high = whole.high[axis] - half;
            float center = low < high ? std::clamp(box.center(axis), low, high) : whole.center(axis);
            return center + (place - box.center(axis)) * larger;
        };
        return Vec3f{grown(0, pos.x), grown(1, pos.y), grown(2, pos.z)};
    };
    auto middleOf = [&](uint32_t piece) { return Vec3f{boxes[piece].center(0), boxes[piece].center(1), boxes[piece].center(2)}; };

    // Of the version before, and where each of its vertices is in the full mesh
    std::vector<Vertex3dUV> verticesBefore = vertices;
    std::vector<uint32_t>   indicesBefore(vertices.size());
    std::iota(indicesBefore.begin(), indicesBefore.end(), 0);
    float                   partBefore = 1;

    std::vector<SimplerMesh> versions;
    for (const auto& [part, error] : Steps) {
        SimplerMesh version;
        version.error = error * leafSize;

        std::vector<uint32_t> newIndex(vertices.size(), UINT32_MAX);
        std::vector<uint32_t> oldIndices;
        auto add = [&](uint32_t index, const Vec3f& pos) {
            if (newIndex[index] == UINT32_MAX) {
                newIndex[index] = static_cast<uint32_t>(version.vertices.size());
                version.vertices.push_back(vertices[index]);
                version.vertices.back().pos = pos;
                oldIndices.push_back(index);
            }
            version.indices.push_back(newIndex[index]);
        };
        if (!others.empty()) {
            for (uint32_t index : simplifyTo(version.error / sizeOf(vertices), meshopt_SimplifyPrune, vertices, others).indices) {
                add(index, vertices[index].pos);
            }
        }
        for (uint32_t index : leaves) {
            uint32_t piece = pieces.of(index);
            if (isLeft(piece, part)) {
                add(index, placeIn(piece, part, vertices[index].pos));
            }
        }

        version.versionBefore = verticesBefore;
        for (size_t i = 0; i < verticesBefore.size(); i++) {
            const uint32_t index = indicesBefore[i];
            const uint32_t piece = pieces.of(index);
            if (isLeaf(boxes[piece])) {
                version.versionBefore[i].pos = isLeft(piece, part) ? placeIn(piece, part, vertices[index].pos) : placeIn(piece, partBefore, middleOf(piece));
            }
        }
        if (addIfSimpler(versions, std::move(version), indices.size())) {
            verticesBefore = versions.back().vertices;
            indicesBefore = std::move(oldIndices);
            partBefore = part;
        }
    }
    return versions;
}

void MeshSimplifier::Job::doNow()
{
    if (isTaken.exchange(true)) {
        isDone.wait(false);
        return;
    }
    try {
        result = hasLeaves ? simplifyLeaves(vertices, indices) : simplify(vertices, indices);
    }
    catch (const std::bad_alloc&) {
        result.clear(); // it only has the full mesh then
    }
    vertices = {};
    indices = {};
    isDone = true;
    isDone.notify_all();
}

MeshSimplifier::~MeshSimplifier()
{
    {
        std::lock_guard lock(mutex);
        isStopping = true;
    }
    changed.notify_all();
    if (thread.joinable()) {
        thread.join();
    }
}

void MeshSimplifier::add(std::shared_ptr<Job> job)
{
    {
        std::lock_guard lock(mutex);
        queue.push_back(std::move(job));
    }
    changed.notify_all();
    if (!thread.joinable()) {
        thread = std::thread([this] { work(); });
    }
}

void MeshSimplifier::finish()
{
    std::unique_lock lock(mutex);
    changed.wait(lock, [this] { return queue.empty() && !isWorking; });
}

// What the thread does
void MeshSimplifier::work()
{
    std::unique_lock lock(mutex);
    while (true) {
        changed.wait(lock, [this] { return isStopping || !queue.empty(); });
        if (isStopping) {
            return;
        }
        std::shared_ptr<Job> job = std::move(queue.front());
        queue.pop_front();
        isWorking = true;
        lock.unlock();
        if (job.use_count() > 1) { // otherwise, the program doesn't have the mesh anymore
            job->doNow();
        }
        job.reset();
        lock.lock();
        isWorking = false;
        changed.notify_all();
    }
}

} // namespace mssm
