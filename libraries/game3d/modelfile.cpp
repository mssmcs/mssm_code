#include "modelfile.h"

#include "cgltf.h"
#include "matrix3d.h"
#include "meshoptimizer.h"
#include "picturefile.h"
#include "tiny_obj_loader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace mssm {

namespace fs = std::filesystem;

namespace {

std::runtime_error problem(const fs::path& path, const std::string& what)
{
    return std::runtime_error("Could not load the model " + path.string() + ": " + what);
}

// Finds a picture that a model file names. Many files have the full path on the computer
// where they were made, so this looks for the name alone too.
std::string findPicture(const fs::path& modelPath, std::string name)
{
    std::ranges::replace(name, '\\', '/');
    fs::path folder = modelPath.parent_path();
    for (const fs::path& path : {folder / name, folder / name.substr(name.find_last_of('/') + 1)}) {
        if (fs::is_regular_file(path)) {
            return path.string();
        }
    }
    throw problem(modelPath, "it needs the picture " + name + ", which should be in the same folder");
}

// For a corner without a normal, use the direction that its triangle faces
void fixNormals(Vertex3dUV& a, Vertex3dUV& b, Vertex3dUV& c)
{
    Vec3d side = crossProduct(Vec3d{b.pos - a.pos}, Vec3d{c.pos - a.pos});
    for (auto* corner : {&a, &b, &c}) {
        double length = Vec3d{corner->normal}.magnitude();
        if (length > 0) {
            corner->normal = Vec3f{Vec3d{corner->normal} / length};
        }
        else if (side.magnitude() > 0) {
            corner->normal = Vec3f{side / side.magnitude()};
        }
    }
}

// Turns a model from positive z to negative z
constexpr ModelMatrix HalfTurn{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1};

template <typename TVertex>
void addTriangle(TriangularMesh<TVertex>& triangles, const TVertex (&corners)[3])
{
    for (const auto& corner : corners) {
        triangles.indices.push_back(static_cast<uint32_t>(triangles.vertices.size()));
        triangles.vertices.push_back(corner);
    }
}

// Triangles that touch get the same vertices where those are equal. The graphics card then works out each of
// them only once, and the renderer can see which triangles are connected when it makes simpler versions.
template <typename TVertex>
void shareVertices(TriangularMesh<TVertex>& triangles)
{
    auto& [vertices, indices] = triangles;
    if (indices.empty()) {
        return;
    }
    std::vector<uint32_t> newIndex(vertices.size());
    std::vector<TVertex>  shared(meshopt_generateVertexRemap(newIndex.data(), indices.data(), indices.size(), vertices.data(), vertices.size(), sizeof(TVertex)));
    meshopt_remapVertexBuffer(shared.data(), vertices.data(), vertices.size(), sizeof(TVertex), newIndex.data());
    meshopt_remapIndexBuffer(indices.data(), indices.data(), indices.size(), newIndex.data());
    vertices = std::move(shared);
}

// ---------------------------------------------------------------------- OBJ

ModelFile readObj(const fs::path& path)
{
    tinyobj::attrib_t                attributes;
    std::vector<tinyobj::shape_t>    shapes;
    std::vector<tinyobj::material_t> materials;
    std::string                      warning;
    std::string                      error;
    std::string                      folder = path.parent_path().string() + "/";
    if (!tinyobj::LoadObj(&attributes, &shapes, &materials, &warning, &error, path.string().c_str(), folder.c_str())) {
        throw problem(path, error);
    }

    ModelFile model;
    auto partWith = [&](std::optional<size_t> picture) -> ModelPart& {
        for (auto& part : model.parts) {
            if (part.picture == picture) {
                return part;
            }
        }
        model.parts.emplace_back().picture = picture;
        return model.parts.back();
    };
    auto pictureOf = [&](const std::string& file) {
        auto found = std::ranges::find(model.pictures, file, &ModelPicture::file);
        if (found == model.pictures.end()) {
            model.pictures.push_back({file, {}});
            return model.pictures.size() - 1;
        }
        return static_cast<size_t>(found - model.pictures.begin());
    };

    // The picture and color of each material, and of having none, which is last
    struct Look {
        std::optional<size_t> picture;
        Vec4f                 color{1, 1, 1, 1};
    };
    std::vector<Look> looks;
    for (const auto& material : materials) {
        Look look;
        if (material.diffuse_texname.empty()) {
            look.color = Vec4f{material.diffuse[0], material.diffuse[1], material.diffuse[2], 1.0f};
        }
        else {
            look.picture = pictureOf(findPicture(path, material.diffuse_texname));
        }
        looks.push_back(look);
    }
    looks.emplace_back();

    for (const auto& shape : shapes) {
        for (size_t triangle = 0; triangle < shape.mesh.indices.size() / 3; triangle++) {
            int         material = shape.mesh.material_ids.at(triangle);
            const Look& look = material >= 0 && material < std::ssize(materials) ? looks[material] : looks.back();
            Vertex3dUV  corners[3];
            for (int i = 0; i < 3; i++) {
                auto  index = shape.mesh.indices[triangle * 3 + i];
                auto& corner = corners[i];
                const float* pos = &attributes.vertices.at(3 * index.vertex_index);
                const float* color = &attributes.colors.at(3 * index.vertex_index); // 1, 1, 1 if the file has none
                corner.pos = Vec3f{pos[0], pos[1], pos[2]};
                corner.color = Vec4f{color[0] * look.color.x, color[1] * look.color.y, color[2] * look.color.z, 1.0f};
                if (index.normal_index >= 0) {
                    const float* normal = &attributes.normals.at(3 * index.normal_index);
                    corner.normal = Vec3f{normal[0], normal[1], normal[2]};
                }
                if (index.texcoord_index >= 0) {
                    const float* uv = &attributes.texcoords.at(2 * index.texcoord_index);
                    corner.uv = Vec2f{uv[0], 1 - uv[1]}; // in OBJ files, v goes up
                }
            }
            fixNormals(corners[0], corners[1], corners[2]);
            for (auto& corner : corners) {
                transform(corner, HalfTurn);
            }
            addTriangle(partWith(look.picture).triangles, corners);
        }
    }
    return model;
}

// --------------------------------------------------------------------- glTF

// glTF stores how much light there is, and not how bright it looks on the screen
float toScreenColor(float light)
{
    light = std::clamp(light, 0.0f, 1.0f);
    return light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1 / 2.4f) - 0.055f;
}

PictureData decodePicture(const fs::path& path, const void* bytes, size_t numBytes)
{
    try {
        return readPicture(bytes, numBytes);
    }
    catch (const std::exception&) {
        throw problem(path, "one of its pictures isn't a PNG or JPEG");
    }
}

// A glTF file can say that its bumps are lower or higher than in the picture
void changeBumps(PictureData& picture, float scale)
{
    for (int i = 0; i < picture.width * picture.height; i++) {
        Color& c = picture.pixels[i];
        Vec3d  normal{(c.r / 127.5 - 1) * scale, (c.g / 127.5 - 1) * scale, c.b / 127.5 - 1};
        double length = normal.magnitude();
        if (length > 0) {
            auto toByte = [length](double v) { return static_cast<int>(std::lround((v / length + 1) * 127.5)); };
            c = Color(toByte(normal.x), toByte(normal.y), toByte(normal.z));
        }
    }
}

// Whether two pictures lie on a surface in the same way. A corner only has one place in a picture.
bool hasSamePlaces(const cgltf_texture_view& a, const cgltf_texture_view& b)
{
    // Without a transform, it has no scale either
    auto placesOf = [](const cgltf_texture_view& view) {
        const auto& t = view.transform;
        int         uvSet = view.has_transform && t.has_texcoord ? t.texcoord : view.texcoord;
        return view.has_transform ? std::array<float, 6>{static_cast<float>(uvSet), t.offset[0], t.offset[1], t.rotation, t.scale[0], t.scale[1]}
                                  : std::array<float, 6>{static_cast<float>(uvSet), 0, 0, 0, 1, 1};
    };
    return placesOf(a) == placesOf(b);
}

class GltfReader
{
    fs::path                                          path;
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data{nullptr, cgltf_free};
    std::vector<ModelPart>                            parts;
    std::vector<ModelPicture>                         pictures;
    std::map<std::pair<const cgltf_image*, float>, size_t> pictureNumbers; // for bumps, with their scale. Otherwise it's 1.

    Skeleton                                          skeleton;
    std::map<const cgltf_node*, int>                  jointNumbers;
    std::map<const void*, uint16_t>                   firstBones; // of each skin, and of each node that moves a whole mesh

public:
    explicit GltfReader(const fs::path& path) : path{path}
    {
        cgltf_options options{};
        cgltf_data*   loaded{};
        check(cgltf_parse_file(&options, path.string().c_str(), &loaded));
        data.reset(loaded);

        for (size_t i = 0; i < data->extensions_required_count; i++) {
            std::string name = data->extensions_required[i];
            if (name.find("compression") != std::string::npos) {
                throw problem(path, "it's compressed. Export it again with compression turned off");
            }
        }
        cgltf_result result = cgltf_load_buffers(&options, data.get(), path.string().c_str());
        if (result == cgltf_result_file_not_found) {
            throw problem(path, "the .bin file that came with it should be in the same folder");
        }
        check(result);
        check(cgltf_validate(data.get()));
    }

    ModelFile read()
    {
        addJoints();
        for (size_t i = 0; i < data->animations_count; i++) {
            Skeleton::Animation animation = readAnimation(data->animations[i]);
            if (animation.name.empty()) {
                animation.name = "Animation " + std::to_string(i + 1);
            }
            if (!animation.tracks.empty()) {
                skeleton.animations.push_back(std::move(animation));
            }
        }

        const cgltf_scene* scene = data->scene ? data->scene : data->scenes_count > 0 ? data->scenes : nullptr;
        if (scene) {
            for (size_t i = 0; i < scene->nodes_count; i++) {
                addNode(*scene->nodes[i]);
            }
        }
        else {
            for (size_t i = 0; i < data->nodes_count; i++) {
                if (!data->nodes[i].parent) {
                    addNode(data->nodes[i]);
                }
            }
        }
        if (skeleton.animations.empty()) {
            stopMoving();
            return {std::move(parts), std::move(pictures), {}};
        }
        return {std::move(parts), std::move(pictures), std::move(skeleton)};
    }

private:
    void check(cgltf_result result) const
    {
        if (result != cgltf_result_success) {
            throw problem(path, "the file is damaged, or isn't a glTF 2 file");
        }
    }

    void addNode(const cgltf_node& node)
    {
        if (node.mesh) {
            for (size_t i = 0; i < node.mesh->primitives_count; i++) {
                addPrimitive(node.mesh->primitives[i], node);
            }
        }
        for (size_t i = 0; i < node.children_count; i++) {
            addNode(*node.children[i]);
        }
    }

    // ------------------------------------------------- joints and animations

    // One for each node in the file
    void addJoints()
    {
        skeleton.toModel = HalfTurn;
        for (size_t i = 0; i < data->nodes_count; i++) {
            if (!data->nodes[i].parent) {
                addJoint(data->nodes[i], -1);
            }
        }
    }

    void addJoint(const cgltf_node& node, int parent)
    {
        Skeleton::Joint joint{parent, {}};
        if (node.has_matrix) {
            std::ranges::copy(node.matrix, joint.matrix.emplace().begin());
        }
        Skeleton::Place place;
        if (node.has_translation) {
            place.pos = {node.translation[0], node.translation[1], node.translation[2]};
        }
        if (node.has_rotation) {
            place.rotation = Rotation::fromQuaternion(node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]);
        }
        if (node.has_scale) {
            place.scale = {node.scale[0], node.scale[1], node.scale[2]};
        }
        int number = static_cast<int>(skeleton.joints.size());
        jointNumbers[&node] = number;
        skeleton.joints.push_back(joint);
        skeleton.rest.push_back(place);
        for (size_t i = 0; i < node.children_count; i++) {
            addJoint(*node.children[i], number);
        }
    }

    Skeleton::Animation readAnimation(const cgltf_animation& animation) const
    {
        Skeleton::Animation result;
        result.name = animation.name ? animation.name : "";
        for (size_t i = 0; i < animation.channels_count; i++) {
            const cgltf_animation_channel& channel = animation.channels[i];
            const cgltf_animation_sampler& sampler = *channel.sampler;

            Skeleton::Track track;
            switch (channel.target_path) {
            case cgltf_animation_path_type_translation: track.changes = Skeleton::Track::Changes::pos; break;
            case cgltf_animation_path_type_rotation:    track.changes = Skeleton::Track::Changes::rotation; break;
            case cgltf_animation_path_type_scale:       track.changes = Skeleton::Track::Changes::scale; break;
            default:                                    continue; // changes of shape aren't supported
            }
            switch (sampler.interpolation) {
            case cgltf_interpolation_type_step:         track.steps = Skeleton::Track::Steps::jump; break;
            case cgltf_interpolation_type_cubic_spline: track.steps = Skeleton::Track::Steps::smooth; break;
            default:                                    track.steps = Skeleton::Track::Steps::linear; break;
            }
            size_t valuesPerTime = track.steps == Skeleton::Track::Steps::smooth ? 3 : 1;
            if (!channel.target_node || sampler.input->count == 0 || sampler.output->count < sampler.input->count * valuesPerTime) {
                continue;
            }
            track.joint = jointNumbers.at(channel.target_node);
            track.times.resize(sampler.input->count);
            for (size_t k = 0; k < track.times.size(); k++) {
                cgltf_accessor_read_float(sampler.input, k, &track.times[k], 1);
            }
            track.values.resize(track.times.size() * valuesPerTime);
            for (size_t k = 0; k < track.values.size(); k++) {
                cgltf_accessor_read_float(sampler.output, k, track.values[k].data(), 4);
            }
            result.length = std::max<double>(result.length, track.times.back());
            result.tracks.push_back(std::move(track));
        }
        return result;
    }

    // Without animations, the triangles can be where the bones are once and for all
    void stopMoving()
    {
        auto matrices = skeleton.matrices(skeleton.rest);
        for (ModelPart& part : parts) {
            for (const SkinnedVertex& vertex : part.skinned.vertices) {
                Vertex3dUV corner = bend(vertex, matrices);
                double     length = Vec3d{corner.normal}.magnitude();
                if (length > 0) {
                    corner.normal = Vec3f{Vec3d{corner.normal} / length};
                }
                part.triangles.vertices.push_back(corner);
            }
            part.triangles.indices = std::move(part.skinned.indices);
            part.skinned = {};
        }
    }

    // The number of a skin's first bone. The others follow it.
    uint16_t bonesOf(const cgltf_skin& skin)
    {
        return addBones(&skin, skin.joints_count, [&](size_t i) {
            Skeleton::Bone bone{jointNumbers.at(skin.joints[i])};
            if (skin.inverse_bind_matrices) {
                cgltf_accessor_read_float(skin.inverse_bind_matrices, i, bone.fromMesh.data(), 16);
            }
            return bone;
        });
    }

    // For a mesh that doesn't bend, such as a helmet. It moves with one bone, which is its node.
    uint16_t boneOf(const cgltf_node& node)
    {
        return addBones(&node, 1, [&](size_t) { return Skeleton::Bone{jointNumbers.at(&node)}; });
    }

    uint16_t addBones(const void* owner, size_t count, auto makeBone)
    {
        auto [found, isNew] = firstBones.try_emplace(owner, static_cast<uint16_t>(skeleton.bones.size()));
        if (isNew) {
            if (skeleton.bones.size() + count > 65535) {
                throw problem(path, "it has too many bones");
            }
            for (size_t i = 0; i < count; i++) {
                skeleton.bones.push_back(makeBone(i));
            }
        }
        return found->second;
    }

    // ----------------------------------------------------- pictures and triangles

    // The part that looks the same as this one, which has no triangles yet
    ModelPart& partLike(ModelPart look)
    {
        auto lookOf = [](const ModelPart& part) { return std::tie(part.picture, part.bumps, part.roughnessAndMetal, part.cutOut, part.roughness, part.metal); };
        for (auto& part : parts) {
            if (lookOf(part) == lookOf(look)) {
                return part;
            }
        }
        parts.push_back(std::move(look));
        return parts.back();
    }

    size_t numberOf(const cgltf_image& image)
    {
        auto found = pictureNumbers.find({&image, 1.0f});
        if (found != pictureNumbers.end()) {
            return found->second;
        }
        pictures.push_back(readPictureOf(image));
        pictureNumbers[{&image, 1.0f}] = pictures.size() - 1;
        return pictures.size() - 1;
    }

    // A model still works without its maps, so this leaves out the ones that are missing or that
    // it can't read, instead of throwing an error
    std::optional<size_t> numberOfMap(const cgltf_texture_view& view, float bumpScale = 1)
    {
        const cgltf_image* image = view.texture ? view.texture->image : nullptr;
        if (!image) {
            return {};
        }
        auto found = pictureNumbers.find({image, bumpScale});
        if (found != pictureNumbers.end()) {
            return found->second;
        }
        try {
            ModelPicture picture = readPictureOf(*image);
            if (!picture.data) {
                picture = {"", readPictureFile(picture.file)};
            }
            if (bumpScale != 1) {
                changeBumps(*picture.data, bumpScale);
            }
            pictures.push_back(std::move(picture));
        }
        catch (const std::runtime_error&) {
            return {};
        }
        pictureNumbers[{image, bumpScale}] = pictures.size() - 1;
        return pictures.size() - 1;
    }

    ModelPicture readPictureOf(const cgltf_image& image) const
    {
        std::string uri = image.uri ? image.uri : "";
        if (image.buffer_view) {
            const uint8_t* bytes = cgltf_buffer_view_data(image.buffer_view);
            if (!bytes) {
                throw problem(path, "one of its pictures is missing");
            }
            return {"", decodePicture(path, bytes, image.buffer_view->size)};
        }
        if (uri.starts_with("data:")) {
            // The picture is written as letters, 4 for every 3 bytes
            size_t start = uri.find(";base64,");
            if (start == std::string::npos) {
                throw problem(path, "one of its pictures is stored in an unusual way");
            }
            std::string letters = uri.substr(start + 8);
            while (letters.ends_with('=')) {
                letters.pop_back();
            }
            size_t numBytes = letters.size() * 3 / 4;
            letters += "===="; // the decoder can look at a few more
            cgltf_options options{};
            void*         bytes{};
            check(cgltf_load_buffer_base64(&options, numBytes, letters.c_str(), &bytes));
            std::unique_ptr<void, decltype(&std::free)> owned{bytes, std::free};
            return {"", decodePicture(path, bytes, numBytes)};
        }
        uri.resize(cgltf_decode_uri(uri.data())); // %20 is a space
        return {findPicture(path, uri), {}};
    }

    // Without a color picture, the first map decides where the corners are in the pictures
    void addMaps(const cgltf_material& material, ModelPart& look, const cgltf_texture_view*& view)
    {
        auto add = [&](std::optional<size_t>& map, const cgltf_texture_view& mapView, float bumpScale = 1) {
            if (mapView.texture && (!view || hasSamePlaces(*view, mapView))) {
                map = numberOfMap(mapView, bumpScale);
                view = map ? &mapView : view;
            }
        };
        if (material.has_pbr_metallic_roughness) {
            const auto& metallicRoughness = material.pbr_metallic_roughness;
            add(look.roughnessAndMetal, metallicRoughness.metallic_roughness_texture);
            // If there is a picture that can't be used, these numbers alone would be wrong. Such files
            // often say that everything is metal, and the picture says where it isn't.
            if (look.roughnessAndMetal || !metallicRoughness.metallic_roughness_texture.texture) {
                look.roughness = metallicRoughness.roughness_factor;
                look.metal = metallicRoughness.metallic_factor;
            }
        }
        add(look.bumps, material.normal_texture, material.normal_texture.scale);
    }

    void addPrimitive(const cgltf_primitive& primitive, const cgltf_node& node)
    {
        bool isStrip = primitive.type == cgltf_primitive_type_triangle_strip;
        bool isFan = primitive.type == cgltf_primitive_type_triangle_fan;
        if (primitive.type != cgltf_primitive_type_triangles && !isStrip && !isFan) {
            return; // points or lines
        }
        const cgltf_accessor* positions = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
        if (!positions) {
            return;
        }

        // The look
        Vec4f                     color{1, 1, 1, 1};
        const cgltf_texture_view* view{}; // says where each corner is in the pictures
        ModelPart                 look;
        if (const cgltf_material* material = primitive.material) {
            const float* factor{};
            if (material->has_pbr_metallic_roughness) {
                factor = material->pbr_metallic_roughness.base_color_factor;
                view = &material->pbr_metallic_roughness.base_color_texture;
            }
            else if (material->has_pbr_specular_glossiness) { // in older files
                factor = material->pbr_specular_glossiness.diffuse_factor;
                view = &material->pbr_specular_glossiness.diffuse_texture;
            }
            if (factor) {
                color = Vec4f{toScreenColor(factor[0]), toScreenColor(factor[1]), toScreenColor(factor[2]), 1.0f};
            }
        }
        if (view && view->texture) {
            if (!view->texture->image) {
                throw problem(path, "its pictures aren't PNG or JPEG. Export it again with one of those");
            }
            look.picture = numberOf(*view->texture->image);
            if (primitive.material->alpha_mode == cgltf_alpha_mode_mask) {
                look.cutOut = std::max(primitive.material->alpha_cutoff, 0.0f);
            }
        }
        else {
            view = nullptr;
        }
        if (primitive.material) {
            addMaps(*primitive.material, look, view);
        }
        int uvSet = 0;
        if (view) {
            uvSet = view->has_transform && view->transform.has_texcoord ? view->transform.texcoord : view->texcoord;
        }

        // The corners
        const cgltf_accessor* normals = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
        const cgltf_accessor* uvs = cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, uvSet);
        const cgltf_accessor* colors = cgltf_find_accessor(&primitive, cgltf_attribute_type_color, 0);
        const cgltf_accessor* bones = cgltf_find_accessor(&primitive, cgltf_attribute_type_joints, 0);
        const cgltf_accessor* weights = cgltf_find_accessor(&primitive, cgltf_attribute_type_weights, 0);

        // A skin goes where its bones are, and the place of its own node doesn't count
        bool     bends = node.skin && bones && weights;
        uint16_t firstBone = bends ? bonesOf(*node.skin) : boneOf(node);
        ModelMatrix   world;
        cgltf_node_transform_world(&node, world.data());
        bool     mirrored = !bends && isMirrored(world);

        std::vector<SkinnedVertex> vertices(positions->count);
        for (size_t i = 0; i < vertices.size(); i++) {
            auto& vertex = vertices[i].corner;
            float v[4] = {0, 0, 0, 1};
            cgltf_accessor_read_float(positions, i, v, 3);
            vertex.pos = Vec3f{v[0], v[1], v[2]};
            if (normals && cgltf_accessor_read_float(normals, i, v, 3)) {
                vertex.normal = Vec3f{v[0], v[1], v[2]};
            }
            if (uvs && cgltf_accessor_read_float(uvs, i, v, 2)) {
                vertex.uv = Vec2f{v[0], v[1]};
                if (view && view->has_transform) {
                    const auto& t = view->transform;
                    float x = v[0] * t.scale[0];
                    float y = v[1] * t.scale[1];
                    float s = std::sin(t.rotation);
                    float c = std::cos(t.rotation);
                    vertex.uv = Vec2f{c * x + s * y + t.offset[0], c * y - s * x + t.offset[1]};
                }
            }
            vertex.color = color;
            if (colors && cgltf_accessor_read_float(colors, i, v, 4)) {
                vertex.color = Vec4f{color.x * toScreenColor(v[0]), color.y * toScreenColor(v[1]), color.z * toScreenColor(v[2]), 1.0f};
            }

            vertices[i].bones.fill(firstBone);
            if (bends) {
                cgltf_uint bone[4] = {};
                float      weight[4] = {};
                cgltf_accessor_read_uint(bones, i, bone, 4);
                cgltf_accessor_read_float(weights, i, weight, 4);
                float total = 0;
                for (int b = 0; b < 4; b++) {
                    if (bone[b] >= node.skin->joints_count) {
                        weight[b] = 0;
                    }
                    total += weight[b];
                }
                for (int b = 0; b < 4 && total > 0; b++) {
                    vertices[i].weights[b] = weight[b] / total;
                    if (weight[b] > 0) {
                        vertices[i].bones[b] = static_cast<uint16_t>(firstBone + bone[b]);
                    }
                }
            }
        }

        // The triangles
        auto&  triangles = partLike(std::move(look)).skinned;
        size_t count = primitive.indices ? primitive.indices->count : vertices.size();
        auto   corner = [&](size_t i) { return vertices.at(primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i); };
        for (size_t i = 0; i + 2 < count; i += isStrip || isFan ? 1 : 3) {
            SkinnedVertex corners[3] = {corner(isFan ? 0 : i), corner(i + 1), corner(i + 2)};
            if (isStrip && i % 2 == 1) { // every second triangle of a strip goes the other way around
                std::swap(corners[1], corners[2]);
            }
            fixNormals(corners[0].corner, corners[1].corner, corners[2].corner);
            if (mirrored) {
                std::swap(corners[1], corners[2]);
            }
            addTriangle(triangles, corners);

            if (primitive.material && primitive.material->double_sided) {
                std::swap(corners[1], corners[2]);
                for (auto& c : corners) {
                    c.corner.normal = Vec3f{-c.corner.normal.x, -c.corner.normal.y, -c.corner.normal.z};
                }
                addTriangle(triangles, corners);
            }
        }
    }
};

} // namespace

ModelFile readModelFile(const std::string& file)
{
    fs::path path = file;
    if (!fs::is_regular_file(path)) {
        throw std::runtime_error("Could not find the model file " + file + ". It should be in the assets folder.");
    }

    std::string type = path.extension().string();
    std::ranges::transform(type, type.begin(), [](unsigned char c) { return std::tolower(c); });

    ModelFile model;
    if (type == ".obj") {
        model = readObj(path);
    }
    else if (type == ".glb" || type == ".gltf") {
        model = GltfReader(path).read();
    }
    else {
        throw problem(path, "its type should be .glb, .gltf or .obj");
    }
    for (ModelPart& part : model.parts) {
        shareVertices(part.triangles);
        shareVertices(part.skinned);
    }
    std::erase_if(model.parts, [](const ModelPart& part) { return part.triangles.indices.empty() && part.skinned.indices.empty(); });
    if (model.parts.empty()) {
        throw problem(path, "it has no triangles");
    }
    return model;
}

} // namespace mssm
