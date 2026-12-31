#include "meshsimplifier.h"

#include <array>
#include <cstddef>
#include <new>

#include "meshoptimizer.h"

namespace mssm {

std::vector<SimplerMesh> simplify(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    // How far the surface can move, as a part of the mesh's size
    constexpr std::array MaxErrors{0.005f, 0.015f, 0.05f};
    // The normals, places in the picture and colors count too, so shiny spots and pictures stay
    // about the same. These say how much.
    constexpr std::array Weights{0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f};
    static_assert(offsetof(Vertex3dUV, uv) == offsetof(Vertex3dUV, normal) + 3 * sizeof(float));
    static_assert(offsetof(Vertex3dUV, color) == offsetof(Vertex3dUV, normal) + 5 * sizeof(float));

    const float* positions = &vertices.front().pos.x;
    const float* others = &vertices.front().normal.x;
    const float  size = meshopt_simplifyScale(positions, vertices.size(), sizeof(Vertex3dUV));

    std::vector<SimplerMesh> versions;
    size_t numBefore = indices.size();
    for (float maxError : MaxErrors) {
        SimplerMesh version;
        version.indices.resize(indices.size());
        float error = 0;
        size_t num = meshopt_simplifyWithAttributes(version.indices.data(), indices.data(), indices.size(),
                                                    positions, vertices.size(), sizeof(Vertex3dUV), others, sizeof(Vertex3dUV),
                                                    Weights.data(), Weights.size(), nullptr, 0, maxError, meshopt_SimplifyLockBorder, &error);
        // (LockBorder leaves the outer edges alone, so there are no gaps between tiles of a landscape)

        // Another version means another draw, so it has to be worth it
        if (num > 0 && num <= numBefore * 3 / 4) {
            version.indices.resize(num);
            version.indices.shrink_to_fit();
            version.error = error * size;
            versions.push_back(std::move(version));
            numBefore = num;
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
        result = simplify(vertices, indices);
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
