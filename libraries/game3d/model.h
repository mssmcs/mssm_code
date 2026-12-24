#ifndef MODEL_H
#define MODEL_H

#include "canvas3d.h"
#include "color.h"
#include "image.h"
#include "staticmesh.h"
#include "vec3d.h"

#include <concepts>
#include <memory>
#include <optional>

namespace mssm {

// What a shape is covered with. You never have to type this: pass a color or an Image.
class Paint
{
    Color                color{WHITE};
    std::optional<Image> picture;
    friend class Model;
public:
    Paint(Color color) : color{color} {}
    Paint(const Image& picture) : picture{picture} {}
};

// What makes meshes and images. You never have to type this either: pass g.
class Loader3d
{
    MeshLoader& meshes;
    friend class Model;
public:
    template <typename G>
        requires std::derived_from<G, MeshLoader>
    Loader3d(G& g) : meshes{g} {}
};

// What something looks like. Many objects can share one, and copies are cheap:
//
//     Model tree = Model::cone(g, 1, 3, GREEN);
//     vector<Object3d> forest;
//     for (int i = 0; i < 100; i++) {
//         forest.emplace_back(tree, Vec3d{g.randomDouble(-50, 50), 1.5, g.randomDouble(-50, 50)});
//     }
//
// Make models before the loop, not in it, because making one is slow.
//
// Every shape is centered on its object's position, and has to be larger than 0. Pass a color
// or an Image as its paint.
class Model
{
    std::shared_ptr<const StaticMesh> mesh;
    Vec3d                             sizeOfBox;

    Model(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint);
public:
    static Model box(Loader3d g, Vec3d size, const Paint& paint = WHITE); // a picture is on all six sides
    static Model sphere(Loader3d g, double radius, const Paint& paint = WHITE); // a map of the world fits around it
    static Model cylinder(Loader3d g, double radius, double height, const Paint& paint = WHITE);
    static Model cone(Loader3d g, double radius, double height, const Paint& paint = WHITE); // the tip is on top

    // A ring that lies flat. The radius goes to the middle of the tube, and the thickness is
    // the distance across the tube.
    static Model torus(Loader3d g, double radius, double thickness, const Paint& paint = WHITE);

    // It can only be seen from above. A picture repeats, and each copy is pictureSize wide and deep.
    static Model floor(Loader3d g, double width, double depth, const Paint& paint = WHITE, double pictureSize = 1);

    // For a shape that you work out yourself. The corners of each triangle have to be
    // counterclockwise when you look at its front, because the back is invisible. The paint is
    // multiplied by the colors of the corners.
    static Model fromTriangles(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint = WHITE);

    Vec3d size() const { return sizeOfBox; } // of the box that it fits in

    // An Object3d is easier to draw
    void draw(Canvas3d& g, const mat4x4& modelMatrix, const MeshLook& look = {}) const { g.drawMesh(*mesh, modelMatrix, look); }
};

} // namespace mssm

#endif // MODEL_H
