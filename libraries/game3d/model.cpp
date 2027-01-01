#include "model.h"

#include "flatpictures.h"
#include "ground.h"
#include "modelfile.h"
#include "modelshapes.h"
#include "paths.h"
#include "picturedata.h"
#include "picturefile.h"
#include "rotation.h"
#include "surfacemaps.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <utility>

namespace mssm {

namespace {

void checkSizes(const std::string& shape, std::initializer_list<double> sizes)
{
    for (double size : sizes) {
        if (!(size > 0)) {
            throw std::invalid_argument("Model::" + shape + ": every size has to be larger than 0");
        }
    }
}

// Grows to fit every point that's added
struct BoxAround {
    Vec3d low;
    Vec3d high;
    bool  isEmpty{true};

    void add(Vec3d p)
    {
        low = isEmpty ? p : Vec3d{std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = isEmpty ? p : Vec3d{std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        isEmpty = false;
    }
    Vec3d size() const { return high - low; }
    Vec3d center() const { return (low + high) / 2; }
};

} // namespace

Model::Model(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint)
{
    const auto& [color, picture, bumps, roughness, metal, isCutOut] = paint.material;
    std::unique_ptr<const StaticMesh> mesh;
    if (bumps || roughness || metal || isCutOut) {
        // Meshes with these always have a picture too
        mesh = std::make_unique<const StaticMesh>(g.meshes, triangles, picture ? *picture : Image(g.images, 1, 1, WHITE),
                                                  SurfaceMaps{bumps, roughness, metal, isCutOut ? 0.5 : 0});
    }
    else if (picture) {
        mesh = std::make_unique<const StaticMesh>(g.meshes, triangles, *picture);
    }
    else {
        mesh = std::make_unique<const StaticMesh>(g.meshes, triangles);
    }
    *this = Model(std::move(mesh), triangles);
}

Model::Model(std::unique_ptr<const StaticMesh> mesh, const TriangularMesh<Vertex3dUV>& triangles)
{
    auto made = std::make_shared<Parts>();
    made->parts.push_back({std::move(mesh), {}, {}});
    for (const auto& vertex : triangles.vertices) {
        made->corners.push_back(vertex.pos);
    }
    made->triangles = triangles.indices;
    *this = Model(made);
}

Model::Model(std::shared_ptr<const Parts> parts, double yaw) : parts{std::move(parts)}, yaw{yaw}
{
    auto turn = Rotation::yawPitchRoll(yaw, 0);
    BoxAround box;
    for (const auto& corner : this->parts->corners) {
        box.add(yaw == 0 ? Vec3d{corner} : turn * Vec3d{corner});
    }
    sizeOfBox = box.size();
    bottom = box.low.y;
}

Model Model::box(Loader3d g, Vec3d size, const Paint& paint)
{
    checkSizes("box", {size.x, size.y, size.z});
    return Model(g, boxTriangles(size, paint.material.color), paint);
}

Model Model::sphere(Loader3d g, double radius, const Paint& paint)
{
    checkSizes("sphere", {radius});
    return Model(g, sphereTriangles(radius, paint.material.color), paint);
}

Model Model::cylinder(Loader3d g, double radius, double height, const Paint& paint)
{
    checkSizes("cylinder", {radius, height});
    return Model(g, cylinderTriangles(radius, height, paint.material.color), paint);
}

Model Model::cone(Loader3d g, double radius, double height, const Paint& paint)
{
    checkSizes("cone", {radius, height});
    return Model(g, coneTriangles(radius, height, paint.material.color), paint);
}

Model Model::torus(Loader3d g, double radius, double thickness, const Paint& paint)
{
    checkSizes("torus", {radius, thickness});
    return Model(g, torusTriangles(radius, thickness, paint.material.color), paint);
}

Model Model::floor(Loader3d g, double width, double depth, const Paint& paint, double pictureSize)
{
    checkSizes("floor", {width, depth, pictureSize});
    return Model(g, floorTriangles(width, depth, pictureSize, paint.material.color), paint);
}

namespace {

Triangles checkedLandscape(double width, double depth, const HeightFunction& height, Color color, double pictureSize, int squares)
{
    checkSizes("landscape", {width, depth, pictureSize, static_cast<double>(squares)});
    Triangles triangles = landscapeTriangles(width, depth, height, color, pictureSize, squares);
    for (const auto& vertex : triangles.vertices) {
        if (!std::isfinite(vertex.pos.y)) {
            throw std::invalid_argument("Model::landscape: the height at " + std::to_string(vertex.pos.x) + ", " + std::to_string(vertex.pos.z) + " isn't a number");
        }
    }
    return triangles;
}

HeightFunction heightsFrom(const std::string& picture, double width, double depth, double height)
{
    checkSizes("landscape", {width, depth}); // before it divides by them

    // The outer pixels are at the edges, and between pixels it goes smoothly from one to the next
    return [=, gray = readGrayPictureFile(Paths::findAsset(picture))](double x, double z) {
        double column = std::clamp(x / width + 0.5, 0.0, 1.0) * (gray.width - 1);
        double row = std::clamp(z / depth + 0.5, 0.0, 1.0) * (gray.height - 1);
        int    left = static_cast<int>(column);
        int    top = static_cast<int>(row);
        int    right = std::min(left + 1, gray.width - 1);
        int    bottom = std::min(top + 1, gray.height - 1);
        auto   pixel = [&](int px, int py) { return static_cast<double>(gray.values[static_cast<size_t>(py) * gray.width + px]); };
        double above = std::lerp(pixel(left, top), pixel(right, top), column - left);
        double below = std::lerp(pixel(left, bottom), pixel(right, bottom), column - left);
        return height * std::lerp(above, below, row - top);
    };
}

} // namespace

Model Model::landscape(Loader3d g, double width, double depth, const HeightFunction& height, const Paint& paint, double pictureSize, int squares)
{
    return Model(g, checkedLandscape(width, depth, height, paint.material.color, pictureSize, squares), paint);
}

Model Model::landscape(Loader3d g, double width, double depth, const std::string& picture, double height, const Paint& paint, double pictureSize, int squares)
{
    return landscape(g, width, depth, heightsFrom(picture, width, depth, height), paint, pictureSize, squares);
}

Model Model::landscape(Loader3d g, double width, double depth, const HeightFunction& height, const Ground& ground, double pictureSize, int squares)
{
    Triangles triangles = checkedLandscape(width, depth, height, WHITE, pictureSize, squares);
    ground.setAmounts(triangles);
    SurfaceMaps maps;
    maps.layers[0] = ground.first; // there is none of it if there are no others, but it hides the repeats
    for (size_t i = 0; i < ground.others.size(); i++) {
        maps.layers[i] = ground.others[i].picture;
    }
    return Model(std::make_unique<const StaticMesh>(g.meshes, triangles, ground.first, maps), triangles);
}

Model Model::landscape(Loader3d g, double width, double depth, const std::string& picture, double height, const Ground& ground, double pictureSize, int squares)
{
    return landscape(g, width, depth, heightsFrom(picture, width, depth, height), ground, pictureSize, squares);
}

Model Model::fromTriangles(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint)
{
    if (triangles.indices.empty()) {
        throw std::invalid_argument("Model::fromTriangles needs at least one triangle");
    }
    auto painted = triangles;
    auto color = paint.material.color.toRealVec4<Vec4f>();
    for (auto& vertex : painted.vertices) {
        vertex.color = Vec4f{vertex.color.x * color.x, vertex.color.y * color.y, vertex.color.z * color.z, vertex.color.w * color.w};
    }
    return Model(g, painted, paint);
}

// Reads a model file, and then sends its pictures and meshes to the graphics card
class Model::LoadingFile : public LoadingJobOf<Model>
{
    Loader3d              g;
    std::string           file;
    std::string           path;
    std::optional<double> longestSide;
    std::string           startOf; // the name of an animation, or empty

    std::vector<ModelPart>       fileParts; // and after them the card with the flat pictures, if there are any
    std::shared_ptr<Parts>       made;
    std::vector<ModelPicture>    pictures;
    std::vector<Image>           images; // the pictures that are sent, or that sender is working on
    std::optional<PictureSender> sender; // of the last one of them

    void read() override;
    bool send(int64_t& bytesLeft) override;
    void addMesh(const ModelPart& part);
public:
    LoadingFile(Loader3d g, const std::string& file, std::optional<double> longestSide, const std::string& startOf)
        : g{g}, file{file}, path{Paths::findAsset(file)}, longestSide{longestSide}, startOf{startOf}
    {
    }
    std::shared_ptr<BackgroundLoader> background() const { return g.images.background(); }
};

void Model::LoadingFile::read()
{
    std::optional<Skeleton> skeleton;
    {
        ModelFile model = readModelFile(path);
        fileParts = std::move(model.parts);
        pictures = std::move(model.pictures);
        skeleton = std::move(model.skeleton);
    }
    if (!startOf.empty() && !skeleton) {
        throw std::invalid_argument("Model::load can't use " + startOf + ", because " + file + " has no animations");
    }

    // Where all of the corners are when nothing is playing
    made = std::make_shared<Parts>();
    Skeleton::Pose pose;
    if (skeleton) {
        pose = startOf.empty() ? skeleton->rest : skeleton->poseAt(skeleton->findAnimation(startOf), 0);
        made->bones = skeleton->matrices(pose);
    }
    BoxAround box;
    for (const auto& part : fileParts) {
        auto numBefore = static_cast<uint32_t>(made->corners.size()); // one of these two is empty
        for (const auto* indices : {&part.triangles.indices, &part.skinned.indices}) {
            for (uint32_t index : *indices) {
                made->triangles.push_back(numBefore + index);
            }
        }
        for (const auto& vertex : part.triangles.vertices) {
            made->corners.push_back(vertex.pos);
        }
        for (const auto& vertex : part.skinned.vertices) {
            made->corners.push_back(bend(vertex, made->bones).pos);
        }
    }
    for (const auto& corner : made->corners) {
        box.add(Vec3d{corner});
    }

    // Center it, and resize it
    Vec3d  size = box.size();
    double longest = std::max({size.x, size.y, size.z});
    double scale = longestSide && longest > 0 ? *longestSide / longest : 1;
    auto   fit = [&](const Vec3f& corner) { return Vec3f{(Vec3d{corner} - box.center()) * scale}; };
    std::ranges::transform(made->corners, made->corners.begin(), fit);
    for (auto& part : fileParts) {
        for (auto& vertex : part.triangles.vertices) {
            vertex.pos = fit(vertex.pos);
        }
    }
    if (skeleton) {
        auto  s = static_cast<float>(scale);
        Vec3f middle = fit({0, 0, 0});
        skeleton->toModel = ModelMatrix{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, middle.x, middle.y, middle.z, 1} * skeleton->toModel;
        made->bones = skeleton->matrices(pose);
        made->skeleton = std::make_shared<const Skeleton>(std::move(*skeleton));
    }

    for (auto& picture : pictures) {
        if (!picture.data) {
            picture.data = readPictureFile(picture.file);
        }
    }
    if (auto flat = takeFlatPictures(fileParts, pictures)) {
        ModelPart& card = fileParts.emplace_back();
        card.triangles = std::move(flat->card);
        card.picture = pictures.size();
        card.bumps = pictures.size() + 1;
        card.cutOut = 0.3; // so that thin leaves don't disappear
        card.roughness = flat->roughness;
        pictures.push_back({"", std::move(flat->colors)});
        pictures.push_back({"", std::move(flat->bumps)});
        made->farPictureRadius = flat->radius;
    }
    result = Model(made); // this measures it, and the meshes are added later
}

bool Model::LoadingFile::send(int64_t& bytesLeft)
{
    while (images.size() < pictures.size() || sender) {
        if (bytesLeft <= 0) {
            return false;
        }
        if (!sender) {
            PictureData picture = std::move(*pictures[images.size()].data);
            auto& image = images.emplace_back(g.images);
            image.img = g.images.createEmptyImg(picture.width, picture.height, picture.isOpaque, false, ImageStyle::smooth);
            sender.emplace(std::move(picture), image.img);
        }
        if (!sender->send(bytesLeft)) {
            return false;
        }
        sender.reset();
    }
    while (made->parts.size() < fileParts.size()) {
        if (bytesLeft <= 0) {
            return false;
        }
        ModelPart& part = fileParts[made->parts.size()];
        addMesh(part);
        bytesLeft -= part.triangles.vertices.size() * sizeof(Vertex3dUV) + part.skinned.vertices.size() * sizeof(SkinnedVertex);
        part = {}; // free the memory
    }
    if (made->farPictureRadius > 0) {
        made->farPicture = std::move(made->parts.back());
        made->parts.pop_back();
    }
    images.clear(); // the meshes have them
    return true;
}

void Model::LoadingFile::addMesh(const ModelPart& part)
{
    auto imageOf = [&](std::optional<size_t> picture) { return picture ? std::optional<Image>{images.at(*picture)} : std::nullopt; };
    const SurfaceMaps maps{imageOf(part.bumps), imageOf(part.roughnessAndMetal), imageOf(part.roughnessAndMetal), part.cutOut};
    std::optional<Image> picture = imageOf(part.picture);
    if (!picture && (made->skeleton || maps.bumps || maps.roughness)) {
        picture.emplace(g.images, 1, 1, WHITE); // meshes with bones or maps always have one
    }
    std::unique_ptr<const StaticMesh> mesh;
    if (made->skeleton) {
        mesh = std::make_unique<const StaticMesh>(g.meshes, part.skinned, *picture, maps);
    }
    else if (picture) {
        mesh = std::make_unique<const StaticMesh>(g.meshes, part.triangles, *picture, maps);
    }
    else {
        mesh = std::make_unique<const StaticMesh>(g.meshes, part.triangles);
    }
    made->parts.push_back({std::move(mesh), part.roughness, part.metal});
}

std::shared_ptr<Model::LoadingFile> Model::openFile(Loader3d g, const std::string& file, std::optional<double> longestSide,
                                                    const std::string& animation)
{
    if (longestSide) {
        checkSizes("load", {*longestSide});
    }
    return std::make_shared<LoadingFile>(g, file, longestSide, animation);
}

Model Model::load(Loader3d g, const std::string& file)
{
    return Loading<Model>(openFile(g, file), nullptr).get();
}

Model Model::load(Loader3d g, const std::string& file, double longestSide)
{
    return Loading<Model>(openFile(g, file, longestSide), nullptr).get();
}

Model Model::load(Loader3d g, const std::string& file, double longestSide, const std::string& animation)
{
    return Loading<Model>(openFile(g, file, longestSide, animation), nullptr).get();
}

Loading<Model> Model::startLoading(Loader3d g, const std::string& file)
{
    auto job = openFile(g, file);
    return {job, job->background()};
}

Loading<Model> Model::startLoading(Loader3d g, const std::string& file, double longestSide)
{
    auto job = openFile(g, file, longestSide);
    return {job, job->background()};
}

Loading<Model> Model::startLoading(Loader3d g, const std::string& file, double longestSide, const std::string& animation)
{
    auto job = openFile(g, file, longestSide, animation);
    return {job, job->background()};
}

std::vector<std::string> Model::animations() const
{
    std::vector<std::string> names;
    if (parts->skeleton) {
        for (const auto& animation : parts->skeleton->animations) {
            names.push_back(animation.name);
        }
    }
    return names;
}

Model Model::turned(double yaw) const
{
    return Model(parts, this->yaw + yaw);
}

void Model::draw(Canvas3d& g, const mat4x4& modelMatrix, const MeshLook& look) const
{
    mat4x4 turn;
    Rotation::yawPitchRoll(yaw, 0).toMatrix(turn);
    mat4x4 matrix;
    mat4x4_mul(matrix, modelMatrix, turn);
    MeshLook meshLook = look;
    if (look.sway > 0) { // all parts bend together
        meshLook.swayBottom = bottom;
        meshLook.swayHeight = sizeOfBox.y;
    }
    if (look.bones.empty()) {
        meshLook.bones = parts->bones;
    }
    for (const auto& part : parts->parts) {
        meshLook.roughness = look.roughness ? look.roughness : part.roughness;
        meshLook.metal = look.metal ? look.metal : part.metal;
        g.drawMesh(*part.mesh, matrix, meshLook);
    }
}

} // namespace mssm
