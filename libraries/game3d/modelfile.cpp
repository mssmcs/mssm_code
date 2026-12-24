#include "modelfile.h"

#include "cgltf.h"
#include "stb_image.h"
#include "tiny_obj_loader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <stdexcept>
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
void fixNormals(Vertex3dUV (&corners)[3])
{
    Vec3d side = crossProduct(Vec3d{corners[1].pos - corners[0].pos}, Vec3d{corners[2].pos - corners[0].pos});
    for (auto& corner : corners) {
        double length = Vec3d{corner.normal}.magnitude();
        if (length > 0) {
            corner.normal = Vec3f{Vec3d{corner.normal} / length};
        }
        else if (side.magnitude() > 0) {
            corner.normal = Vec3f{side / side.magnitude()};
        }
    }
}

void addTriangle(Triangles& triangles, const Vertex3dUV (&corners)[3])
{
    for (auto corner : corners) {
        // Turn it to face toward negative z
        corner.pos = Vec3f{-corner.pos.x, corner.pos.y, -corner.pos.z};
        corner.normal = Vec3f{-corner.normal.x, corner.normal.y, -corner.normal.z};
        triangles.indices.push_back(static_cast<uint32_t>(triangles.vertices.size()));
        triangles.vertices.push_back(corner);
    }
}

// ---------------------------------------------------------------------- OBJ

std::vector<ModelPart> readObj(const fs::path& path)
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

    std::vector<ModelPart> parts;
    auto partWith = [&](const std::string& pictureFile) -> ModelPart& {
        for (auto& part : parts) {
            if (part.pictureFile == pictureFile) {
                return part;
            }
        }
        parts.emplace_back().pictureFile = pictureFile;
        return parts.back();
    };

    // The picture and color of each material, and of having none, which is last
    struct Look {
        std::string picture;
        Vec4f       color{1, 1, 1, 1};
    };
    std::vector<Look> looks;
    for (const auto& material : materials) {
        Look look;
        if (material.diffuse_texname.empty()) {
            look.color = Vec4f{material.diffuse[0], material.diffuse[1], material.diffuse[2], 1.0f};
        }
        else {
            look.picture = findPicture(path, material.diffuse_texname);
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
            fixNormals(corners);
            addTriangle(partWith(look.picture).triangles, corners);
        }
    }
    return parts;
}

// --------------------------------------------------------------------- glTF

// The same layout as cgltf's: by column
using Matrix = std::array<float, 16>;

Matrix multiply(const Matrix& a, const Matrix& b)
{
    Matrix result{};
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            for (int i = 0; i < 4; i++) {
                result[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
            }
        }
    }
    return result;
}

Vec3d column(const Matrix& m, int i)
{
    return {m[i * 4], m[i * 4 + 1], m[i * 4 + 2]};
}

void transform(Vertex3dUV& vertex, const Matrix& m)
{
    Vec3d x = column(m, 0);
    Vec3d y = column(m, 1);
    Vec3d z = column(m, 2);
    Vec3d p{vertex.pos};
    Vec3d n{vertex.normal};
    vertex.pos = Vec3f{x * p.x + y * p.y + z * p.z + column(m, 3)};

    // This keeps normals at a right angle to the surface when the model is stretched. Swapping
    // a mirrored triangle's corners is up to the caller.
    double mirrored = dot(x, crossProduct(y, z)) < 0 ? -1 : 1;
    vertex.normal = Vec3f{(crossProduct(y, z) * n.x + crossProduct(z, x) * n.y + crossProduct(x, y) * n.z) * mirrored};
}

bool isMirrored(const Matrix& m)
{
    return dot(column(m, 0), crossProduct(column(m, 1), column(m, 2))) < 0;
}

// glTF stores how much light there is, and not how bright it looks on the screen
float toScreenColor(float light)
{
    light = std::clamp(light, 0.0f, 1.0f);
    return light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1 / 2.4f) - 0.055f;
}

PictureData decodePicture(const fs::path& path, const void* bytes, size_t numBytes)
{
    int width{};
    int height{};
    int channels{};
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
        stbi_load_from_memory(static_cast<const stbi_uc*>(bytes), static_cast<int>(numBytes), &width, &height, &channels, 4), stbi_image_free};
    if (!pixels) {
        throw problem(path, "one of its pictures isn't a PNG or JPEG");
    }
    static_assert(sizeof(Color) == 4, "stb_image gives 4 bytes per pixel");
    size_t count = size_t{1} * width * height;
    PictureData picture{width, height, std::make_unique<Color[]>(count)};
    std::memcpy(picture.pixels.get(), pixels.get(), count * 4);
    return picture;
}

class GltfReader
{
    fs::path                                          path;
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data{nullptr, cgltf_free};
    std::vector<ModelPart>                            parts;
    std::vector<const cgltf_image*>                   images; // the one of each part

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

    std::vector<ModelPart> read()
    {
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
        return std::move(parts);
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
            Matrix world;
            cgltf_node_transform_world(&node, world.data());
            auto joints = node.skin ? jointMatrices(*node.skin) : std::vector<Matrix>{};
            for (size_t i = 0; i < node.mesh->primitives_count; i++) {
                addPrimitive(node.mesh->primitives[i], world, joints);
            }
        }
        for (size_t i = 0; i < node.children_count; i++) {
            addNode(*node.children[i]);
        }
    }

    // How each bone moves the skin from where it was made to where the bone is now
    static std::vector<Matrix> jointMatrices(const cgltf_skin& skin)
    {
        std::vector<Matrix> matrices(skin.joints_count);
        for (size_t i = 0; i < matrices.size(); i++) {
            cgltf_node_transform_world(skin.joints[i], matrices[i].data());
            Matrix inverseBind;
            if (skin.inverse_bind_matrices && cgltf_accessor_read_float(skin.inverse_bind_matrices, i, inverseBind.data(), 16)) {
                matrices[i] = multiply(matrices[i], inverseBind);
            }
        }
        return matrices;
    }

    ModelPart& partWith(const cgltf_image* image)
    {
        for (size_t i = 0; i < parts.size(); i++) {
            if (images[i] == image) {
                return parts[i];
            }
        }
        ModelPart part;
        if (image) {
            loadPicture(*image, part);
        }
        images.push_back(image);
        parts.push_back(std::move(part));
        return parts.back();
    }

    void loadPicture(const cgltf_image& image, ModelPart& part) const
    {
        std::string uri = image.uri ? image.uri : "";
        if (image.buffer_view) {
            const uint8_t* bytes = cgltf_buffer_view_data(image.buffer_view);
            if (!bytes) {
                throw problem(path, "one of its pictures is missing");
            }
            part.picture = decodePicture(path, bytes, image.buffer_view->size);
        }
        else if (uri.starts_with("data:")) {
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
            part.picture = decodePicture(path, bytes, numBytes);
        }
        else {
            uri.resize(cgltf_decode_uri(uri.data())); // %20 is a space
            part.pictureFile = findPicture(path, uri);
        }
    }

    void addPrimitive(const cgltf_primitive& primitive, const Matrix& world, const std::vector<Matrix>& joints)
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
        const cgltf_texture_view* view{};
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
        const cgltf_image* image{};
        int                uvSet = 0;
        if (view && view->texture) {
            image = view->texture->image;
            if (!image) {
                throw problem(path, "its pictures aren't PNG or JPEG. Export it again with one of those");
            }
            uvSet = view->has_transform && view->transform.has_texcoord ? view->transform.texcoord : view->texcoord;
        }

        // The corners
        const cgltf_accessor* normals = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
        const cgltf_accessor* uvs = cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, uvSet);
        const cgltf_accessor* colors = cgltf_find_accessor(&primitive, cgltf_attribute_type_color, 0);
        const cgltf_accessor* bones = cgltf_find_accessor(&primitive, cgltf_attribute_type_joints, 0);
        const cgltf_accessor* weights = cgltf_find_accessor(&primitive, cgltf_attribute_type_weights, 0);

        std::vector<Vertex3dUV> vertices(positions->count);
        bool                    mirrored = joints.empty() && isMirrored(world);
        for (size_t i = 0; i < vertices.size(); i++) {
            auto& vertex = vertices[i];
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

            Matrix matrix = world;
            if (!joints.empty() && bones && weights) {
                cgltf_uint bone[4] = {};
                float      weight[4] = {};
                cgltf_accessor_read_uint(bones, i, bone, 4);
                cgltf_accessor_read_float(weights, i, weight, 4);
                matrix.fill(0);
                for (int b = 0; b < 4; b++) {
                    if (weight[b] > 0 && bone[b] < joints.size()) {
                        for (int k = 0; k < 16; k++) {
                            matrix[k] += weight[b] * joints[bone[b]][k];
                        }
                    }
                }
            }
            transform(vertex, matrix);
        }

        // The triangles
        auto&  triangles = partWith(image).triangles;
        size_t count = primitive.indices ? primitive.indices->count : vertices.size();
        auto   corner = [&](size_t i) { return vertices.at(primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i); };
        for (size_t i = 0; i + 2 < count; i += isStrip || isFan ? 1 : 3) {
            Vertex3dUV corners[3] = {corner(isFan ? 0 : i), corner(i + 1), corner(i + 2)};
            if (mirrored != (isStrip && i % 2 == 1)) { // every second triangle of a strip goes the other way around
                std::swap(corners[1], corners[2]);
            }
            fixNormals(corners);
            addTriangle(triangles, corners);

            if (primitive.material && primitive.material->double_sided) {
                std::swap(corners[1], corners[2]);
                for (auto& c : corners) {
                    c.normal = Vec3f{-c.normal.x, -c.normal.y, -c.normal.z};
                }
                addTriangle(triangles, corners);
            }
        }
    }
};

} // namespace

std::vector<ModelPart> readModelFile(const std::string& file)
{
    fs::path path = file;
    if (!fs::is_regular_file(path)) {
        throw std::runtime_error("Could not find the model file " + file + ". It should be in the assets folder.");
    }

    std::string type = path.extension().string();
    std::ranges::transform(type, type.begin(), [](unsigned char c) { return std::tolower(c); });

    std::vector<ModelPart> parts;
    if (type == ".obj") {
        parts = readObj(path);
    }
    else if (type == ".glb" || type == ".gltf") {
        parts = GltfReader(path).read();
    }
    else {
        throw problem(path, "its type should be .glb, .gltf or .obj");
    }
    std::erase_if(parts, [](const ModelPart& part) { return part.triangles.indices.empty(); });
    if (parts.empty()) {
        throw problem(path, "it has no triangles");
    }
    return parts;
}

} // namespace mssm
