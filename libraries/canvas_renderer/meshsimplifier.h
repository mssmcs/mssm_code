#ifndef MESHSIMPLIFIER_H
#define MESHSIMPLIFIER_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "vertex3duv.h"

namespace mssm {

// The same mesh with fewer triangles
struct SimplerMesh {
    std::vector<Vertex3dUV> vertices; // empty if it uses some of the full mesh's
    std::vector<uint32_t> indices;  // 3 for each triangle
    float                 error{0}; // about how far its surface is from the full mesh on average, in the mesh's units

    // For a smooth change to this one: where each vertex of the version before it goes until it looks the same
    // as this. That's the full mesh for the first one. Empty if it can't be smooth.
    std::vector<Vertex3dUV> versionBefore;
};

// From the one with the most triangles to the one with the fewest. A mesh that can't lose many
// triangles without looking different has fewer versions, or none.
std::vector<SimplerMesh> simplify(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices);

// The same for a cut-out, such as the leaves of a tree. A flat leaf can't have fewer triangles, so this
// leaves out more and more of them, and makes the others larger. The error is chosen by how that looks,
// because the surface doesn't stay in place. The changes are smooth: leaves shrink until they are gone, while
// the others grow. Without many leaves, this does the same as simplify.
std::vector<SimplerMesh> simplifyLeaves(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices);

// Simplifies meshes in another thread while the program goes on, because a large one takes a while
class MeshSimplifier {
public:
    class Job {
        std::vector<Vertex3dUV>  vertices;
        std::vector<uint32_t>    indices;
        bool                     hasLeaves;
        std::vector<SimplerMesh> result;
        std::atomic<bool>        isTaken{false}; // by the thread that does it
        std::atomic<bool>        isDone{false};

    public:
        // hasLeaves: whether to use simplifyLeaves
        Job(std::vector<Vertex3dUV> vertices, std::vector<uint32_t> indices, bool hasLeaves = false)
            : vertices{std::move(vertices)}, indices{std::move(indices)}, hasLeaves{hasLeaves}
        {}

        bool isReady() const { return isDone; }
        void doNow();                               // does it in this thread, or waits if another one already does it
        std::vector<SimplerMesh>& versions() { return result; } // don't use it before it's ready
    };

private:
    std::mutex                       mutex; // for everything up to isStopping
    std::condition_variable          changed;
    std::deque<std::shared_ptr<Job>> queue;
    bool                             isWorking{false};
    bool                             isStopping{false};
    std::thread                      thread; // starts with the first job

    void work();

public:
    MeshSimplifier() = default;
    ~MeshSimplifier(); // waits for the mesh that it's working on, but not for those in the queue

    MeshSimplifier(const MeshSimplifier&) = delete;
    MeshSimplifier& operator=(const MeshSimplifier&) = delete;

    void add(std::shared_ptr<Job> job); // it's skipped if nothing else has it anymore
    void finish();                      // waits until all of them are done
};

} // namespace mssm

#endif // MESHSIMPLIFIER_H
