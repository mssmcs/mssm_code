#ifndef GROUND_H
#define GROUND_H

#include "image.h"
#include "modelshapes.h"
#include "staticmesh.h"

#include <functional>
#include <memory>
#include <vector>

namespace mssm {

class Loader3d;

// Up to four pictures that blend into each other, for Model::landscape and Land:
//
//     Ground ground(Image(g, "grass.jpg"));
//     ground.addWhere(Image(g, "dirt.jpg"), howMuchDirt);
//     ground.addOnSlopes(Image(g, "rock.jpg"), 0.6);
//     Object3d land(Model::landscape(g, 1000, 1000, hills, ground, 2.5));
//
// Each picture covers the ones before it. Where two of them meet, the brighter parts show first, so
// stones stick out of the grass. Each picture is also mixed with a much larger copy of itself, so
// it's hard to see that it repeats.
//
// How much there is of each is only known at the corners of the landscape's squares. For thin
// paths, give it more squares.
class Ground
{
    struct Layer {
        Image                                    picture;
        std::function<double(const Vertex3dUV&)> amount;
    };
    Image              first;
    std::vector<Layer> others;

    void add(const Image& picture, std::function<double(const Vertex3dUV&)> amount);
    void setAmounts(Triangles& landscape) const; // in the colors of the corners. See SurfaceMaps::layers.
    std::unique_ptr<const StaticMesh> makeMesh(const Loader3d& g, const Triangles& landscape) const;
    friend class Model;
    friend class Land;
public:
    explicit Ground(const Image& picture) : first{picture} {}

    // The function says how much of the picture there is at x and z, from 0 for nothing to 1 for
    // only this picture:
    //
    //     double howMuchDirt(double x, double z)
    //     {
    //         return 2 - abs(x - 10 * sin(z / 20)); // a path that winds
    //     }
    //
    // Less than 0 is the same as 0, and more than 1 is the same as 1.
    void addWhere(const Image& picture, const std::function<double(double x, double z)>& amount);

    // Where the ground is steeper than this angle, in radians. It's 0 for flat ground, and 0.6 is
    // about 35 degrees. Around that angle, the picture blends into the others.
    void addOnSlopes(const Image& picture, double steepness);
};

} // namespace mssm

#endif // GROUND_H
