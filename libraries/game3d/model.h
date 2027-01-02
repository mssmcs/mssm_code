#ifndef MODEL_H
#define MODEL_H

#include "canvas3d.h"
#include "color.h"
#include "image.h"
#include "loading.h"
#include "modelshapes.h"
#include "skeleton.h"
#include "staticmesh.h"
#include "vec3d.h"

#include <concepts>
#include <memory>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mssm {

class Ground;
class Loader3d;

// Pictures that make a shape look like something real. All of them are optional:
//
//     Material bricks{
//         .picture = Image(g, "bricks.png"),
//         .bumps = Image(g, "bricks_normal.png"),
//         .roughness = Image(g, "bricks_roughness.png")
//     };
//     Object3d wall{Model::box(g, {4, 3, 0.2}, bricks), {0, 1.5, 0}};
//
// They work best if they belong together, and they usually do if you download them. If there are
// two pictures for bumps, take the one for OpenGL. With the one for DirectX, bumps look like dents.
//
// An object's own roughness and metal still work. They're multiplied by the pictures.
struct Material {
    Color                color{WHITE}; // the picture is multiplied by this
    std::optional<Image> picture{};
    std::optional<Image> bumps{};      // the "normal map". The shape stays flat, but light shows bumps.
    std::optional<Image> roughness{};  // black for a mirror, and white for something dull
    std::optional<Image> metal{};      // white for metal, and black for everything else

    // For leaves, grass and fences: the see-through parts of the picture are cut away. The others are
    // solid, so they have shadows, both of their sides show, and they can be in any order.
    bool isCutOut{false};
};

// What a shape is covered with. You never have to type this: pass a color, an Image or a Material.
class Paint
{
    Material material;
    std::unique_ptr<const StaticMesh> makeMesh(const Loader3d& g, const TriangularMesh<Vertex3dUV>& triangles) const;
    friend class Model;
    friend class Land;
public:
    Paint(Color color) : material{.color = color} {}
    Paint(const Image& picture) : material{.picture = picture} {}
    Paint(const Material& material) : material{material} {}
};

// What makes meshes and images. You never have to type this either: pass g.
class Loader3d
{
    MeshLoader&  meshes;
    ImageLoader& images;
    friend class Model;
    friend class Paint;
    friend class Ground;
public:
    template <typename G>
        requires std::derived_from<G, MeshLoader> && std::derived_from<G, ImageLoader>
    Loader3d(G& g) : meshes{g}, images{g} {}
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
// ModelCopies is a faster way to draw thousands that don't move.
//
// Every shape is centered on its object's position, and has to be larger than 0. Pass a color
// or an Image as its paint, or a Material with several pictures.
class Model
{
    // Copies share this
    struct Part {
        std::unique_ptr<const StaticMesh> mesh;
        std::optional<double>             roughness; // from the file
        std::optional<double>             metal;
    };
    struct Parts {
        std::vector<Part>                              parts; // one for each picture and material
        std::optional<Part>                            farPicture; // see flatpictures.h. ModelCopies draws it instead of the parts.
        double                                         farPictureRadius{0};
        std::vector<Vec3f>                             corners;
        std::vector<uint32_t>                          triangles; // 3 indices of corners for each
        std::shared_ptr<const Skeleton>                skeleton; // empty if the model has no animations
        std::vector<BoneMatrix>                        bones;    // for when nothing is playing
    };

    std::shared_ptr<const Parts> parts;
    double                       yaw{0};
    Vec3d                        sizeOfBox;
    double                       bottom{0}; // the y of the lowest corner

    Model(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint);
    Model(std::unique_ptr<const StaticMesh> mesh, const TriangularMesh<Vertex3dUV>& triangles);
    explicit Model(std::shared_ptr<const Parts> parts, double yaw = 0);
    class LoadingFile;
    static std::shared_ptr<LoadingFile> openFile(Loader3d g, const std::string& file, std::optional<double> longestSide = {},
                                                 const std::string& animation = "");
    friend class Object3d; // plays the animations
    friend class ModelCopies;
    friend class Land;
    friend class LandTile;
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

    // Hills to walk on, with Walls::addGround. height says how high the ground is at x and z:
    //
    //     double hills(double x, double z)
    //     {
    //         return 5 * sin(x / 40) * cos(z / 50);
    //     }
    //     ...
    //     Object3d ground(Model::landscape(g, 1000, 1000, hills, GREEN));
    //
    // The heights are above or below the object's position. The longer side has as many squares as
    // squares says, and the ground is flat between their corners. The paint works as for a floor.
    static Model landscape(Loader3d g, double width, double depth, const HeightFunction& height, const Paint& paint = WHITE,
                           double pictureSize = 1, int squares = DefaultSquares);

    // The same, but from a gray picture in the assets folder. Black is at 0, and white is as high as
    // height says. The top of the picture is toward negative z. A PNG file with 16 bits per pixel is
    // the smoothest, because the others only have 256 different heights.
    //
    //     Object3d ground(Model::landscape(g, 1000, 1000, "valley.png", 80, GREEN));
    static Model landscape(Loader3d g, double width, double depth, const std::string& picture, double height, const Paint& paint = WHITE,
                           double pictureSize = 1, int squares = DefaultSquares);

    // The same two, but with several pictures that blend into each other, such as grass, dirt and rock.
    // See ground.h. For land that never ends, see land.h.
    static Model landscape(Loader3d g, double width, double depth, const HeightFunction& height, const Ground& ground,
                           double pictureSize = 1, int squares = DefaultSquares);
    static Model landscape(Loader3d g, double width, double depth, const std::string& picture, double height, const Ground& ground,
                           double pictureSize = 1, int squares = DefaultSquares);

    // For a shape that you work out yourself. The corners of each triangle have to be
    // counterclockwise when you look at its front, because the back is invisible. The paint is
    // multiplied by the colors of the corners.
    static Model fromTriangles(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint = WHITE);

    // Reads a glTF (.glb or .gltf) or OBJ file, with its colors and pictures:
    //
    //     Model knight = Model::load(g, "knight.glb", 1.8);
    //
    // The file goes in the assets folder, together with any .mtl, .bin and picture files that
    // came with it. longestSide resizes the model. If the file has animations,
    // an Object3d can play them.
    //
    // glTF files can also have pictures for bumps, roughness and metal, as in a Material. Pictures
    // of these that are missing or aren't PNG or JPEG are left out. Leaves and other parts with the
    // alpha mode "mask" are cut out, as with isCutOut in a Material.
    static Model load(Loader3d g, const std::string& file);
    static Model load(Loader3d g, const std::string& file, double longestSide);

    // Characters often have their arms straight out to the sides until an animation plays, and
    // that makes their size too wide for collisions. With the name of an animation, the model
    // looks like the start of that one instead, and has its size:
    //
    //     Model knight = Model::load(g, "knight.glb", 1.8, "Idle");
    static Model load(Loader3d g, const std::string& file, double longestSide, const std::string& animation);

    // These load the file while the program keeps drawing, for large files and loading screens.
    // See Loading.
    static Loading<Model> startLoading(Loader3d g, const std::string& file);
    static Loading<Model> startLoading(Loader3d g, const std::string& file, double longestSide);
    static Loading<Model> startLoading(Loader3d g, const std::string& file, double longestSide, const std::string& animation);

    // The same model, but it faces another way when its object isn't turned. A positive yaw
    // turns it left. Files usually have a model's front toward positive z, and load turns it
    // to negative z. If yours still faces the wrong way, use Model::load(...).turned(pi).
    // Use this for walls that go another way too, because it also turns the size.
    Model turned(double yaw) const;

    Vec3d size() const { return sizeOfBox; } // of the box that it fits in

    std::vector<std::string> animations() const; // the names of the ones that came with the file

    // An Object3d is easier to draw
    void draw(Canvas3d& g, const mat4x4& modelMatrix, const MeshLook& look = {}) const;
};

} // namespace mssm

#endif // MODEL_H
