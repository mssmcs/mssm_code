#include "canvasrenderer.h"
#include "expectnear.h"
#include "flatpictures.h"
#include "modelcopies.h"
#include "modelfile.h"
#include "object3d.h"
#include "paths.h"
#include "softwarebackend.h"
#include "stb_image_write.h"
#include "testloader.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <string>

using namespace mssm;
namespace fs = std::filesystem;
using std::string;

class ModelFileTest : public ::testing::Test
{
protected:
    fs::path folder = fs::temp_directory_path() / "game3d model file test";
    SoftwareBackend backend;
    TestLoader loader{backend};

    void SetUp() override
    {
        fs::remove_all(folder);
        fs::create_directories(folder);
    }
    void TearDown() override { fs::remove_all(folder); }

    string write(const string& name, const string& text)
    {
        std::ofstream(folder / name, std::ios::binary) << text;
        return (folder / name).string();
    }

    void writePicture(const string& name)
    {
        const Color pixels[] = {RED, GREEN, BLUE, WHITE, BLACK, YELLOW};
        ASSERT_TRUE(stbi_write_png((folder / name).string().c_str(), 3, 2, 4, pixels, 12));
    }

    // CanvasRenderer needs them
    static void copyFonts()
    {
        fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
    }

    static string messageOf(auto function)
    {
        try {
            function();
        }
        catch (const std::exception& e) {
            return e.what();
        }
        return "";
    }

    static string base64(const string& bytes)
    {
        const char* letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        string result;
        for (size_t i = 0; i < bytes.size(); i += 3) {
            unsigned group = 0;
            for (size_t k = 0; k < 3; k++) {
                group = group << 8 | (i + k < bytes.size() ? static_cast<unsigned char>(bytes[i + k]) : 0);
            }
            for (size_t k = 0; k < 4; k++) {
                result += i + k <= bytes.size() ? letters[group >> (18 - 6 * k) & 63] : '=';
            }
        }
        return result;
    }

    static string bytesOf(const auto& values)
    {
        string bytes;
        for (auto value : values) {
            auto raw = std::bit_cast<std::array<char, sizeof(value)>>(value);
            bytes.append(raw.begin(), raw.end());
        }
        return bytes;
    }

    // One triangle with corners at 0, 0, 0 and 2, 0, 0 and 0, 1, 0, which faces positive z.
    // Its bones, if it's told to use them, have weights of 1.
    static string gltf(const string& nodes, const string& material, const string& extra = "", bool hasBones = false)
    {
        string bytes = bytesOf(std::vector<float>{0, 0, 0, 2, 0, 0, 0, 1, 0,          // positions, 36 bytes
                                                  0, 1, 1, 1, 0, 0,                   // uvs, 24
                                                  1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, // weights, 48
                                                  1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -5, 0, 1}) // inverse bind, 64
                       + bytesOf(std::vector<uint8_t>(12, 0))                         // bone numbers, 12
                       + bytesOf(std::vector<float>{0, 1,                             // times of an animation, 8
                                                    0, 5, 0, 4, 5, 0});               // and its positions, 24
        string bones = hasBones ? R"(, "JOINTS_0": 4, "WEIGHTS_0": 2)" : "";
        return R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": )" + nodes
               + R"(, "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1)" + bones
               + R"(}, "material": 0}]}], "materials": [)" + material + "]" + extra
               + R"(, "accessors": [
                     {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [2, 1, 0]},
                     {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC2"},
                     {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"},
                     {"bufferView": 3, "componentType": 5126, "count": 1, "type": "MAT4"},
                     {"bufferView": 4, "componentType": 5121, "count": 3, "type": "VEC4"},
                     {"bufferView": 5, "componentType": 5126, "count": 2, "type": "SCALAR", "min": [0], "max": [1]},
                     {"bufferView": 6, "componentType": 5126, "count": 2, "type": "VEC3"}],
                   "bufferViews": [
                     {"buffer": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 24},
                     {"buffer": 0, "byteOffset": 60, "byteLength": 48}, {"buffer": 0, "byteOffset": 108, "byteLength": 64},
                     {"buffer": 0, "byteOffset": 172, "byteLength": 12}, {"buffer": 0, "byteOffset": 184, "byteLength": 8},
                     {"buffer": 0, "byteOffset": 192, "byteLength": 24}],
                   "buffers": [{"byteLength": )"
               + std::to_string(bytes.size()) + R"(, "uri": "data:application/octet-stream;base64,)" + base64(bytes) + R"("}]})";
    }

    // Two of those triangles. The first one is a skin with one bone, which is at 3, 7, 0 and was
    // at 0, 5, 0 when the skin was made. The second one is twice as large, mirrored, and hangs
    // from that bone, 1 above it. "Slide" moves the bone from 0, 5, 0 to 4, 5, 0 in a second.
    static string animatedGltf()
    {
        return gltf(R"([{"children": [1, 2]}, {"mesh": 0, "skin": 0, "translation": [100, 0, 0]},
                        {"translation": [3, 7, 0], "children": [3]}, {"mesh": 0, "translation": [0, 1, 0], "scale": [-2, 2, 2]}])",
                    "{}",
                    R"(, "skins": [{"joints": [2], "inverseBindMatrices": 3}], "animations": [
                         {"name": "Slide", "samplers": [{"input": 5, "output": 6}],
                          "channels": [{"sampler": 0, "target": {"node": 2, "path": "translation"}}]}])",
                    true);
    }

    static void expectColor(const Vec4f& actual, double r, double g, double b)
    {
        EXPECT_NEAR(actual.x, r, 0.005);
        EXPECT_NEAR(actual.y, g, 0.005);
        EXPECT_NEAR(actual.z, b, 0.005);
    }
};

// ---------------------------------------------------------------------- OBJ

TEST_F(ModelFileTest, ObjFacesKeepTheirOwnColors)
{
    write("two.mtl", "newmtl red\nKd 1 0 0\nnewmtl green\nKd 0 1 0\n");
    auto parts = readModelFile(write("two.obj", "mtllib two.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
                                                "usemtl red\nf 1 2 3\nusemtl green\nf 1 3 4\n")).parts;
    ASSERT_EQ(parts.size(), 1u);
    auto& corners = parts[0].triangles.vertices;
    ASSERT_EQ(corners.size(), 6u); // they share two corners in the file
    for (int i = 0; i < 6; i++) {
        i < 3 ? expectColor(corners[i].color, 1, 0, 0) : expectColor(corners[i].color, 0, 1, 0);
        // The file has no normals, and its triangles face toward positive z. They're turned around.
        expectNear(Vec3d{corners[i].normal.x, corners[i].normal.y, corners[i].normal.z}, {0, 0, -1});
    }
    expectNear(Vec3d{corners[1].pos.x, corners[1].pos.y, corners[1].pos.z}, {-1, 0, 0});
}

TEST_F(ModelFileTest, TrianglesShareTheirEqualVertices)
{
    // Two triangles of a square, and one that is bent away from them and has another normal
    auto file = write("a.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 1 0 1\nf 1 2 3\nf 1 3 4\nf 2 5 3\n");
    auto parts = readModelFile(file).parts;
    ASSERT_EQ(parts.size(), 1u);
    auto& [vertices, indices] = parts[0].triangles;
    EXPECT_EQ(indices.size(), 9u);
    EXPECT_EQ(vertices.size(), 7u);
    EXPECT_EQ(indices[3], indices[0]);
    EXPECT_EQ(indices[4], indices[2]);
    EXPECT_NE(indices[8], indices[2]); // at the same place
}

TEST_F(ModelFileTest, ObjFindsItsPicture)
{
    writePicture("wood.png");
    write("a.mtl", "newmtl wood\nKd 0 0 0\nmap_Kd C:\\Users\\someone\\wood.png\nnewmtl plain\nKd 0 0 1\n");
    auto file = write("a.OBJ", "mtllib a.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 0.75\n"
                               "usemtl wood\nf 1/1 2/2 3/3\nusemtl plain\nf 1 2 3 4\n");
    auto model = readModelFile(file);
    auto& parts = model.parts;
    ASSERT_EQ(parts.size(), 2u);
    ASSERT_EQ(model.pictures.size(), 1u);
    EXPECT_EQ(parts[0].picture, 0u);
    EXPECT_EQ(fs::path(model.pictures[0].file), folder / "wood.png");
    expectColor(parts[0].triangles.vertices[2].color, 1, 1, 1);
    EXPECT_FLOAT_EQ(parts[0].triangles.vertices[2].uv.y, 0.25f); // from the top
    EXPECT_FALSE(parts[1].picture);
    EXPECT_EQ(parts[1].triangles.indices.size(), 6u); // a face with 4 corners

    fs::remove(folder / "wood.png");
    string message = messageOf([&] { readModelFile(file); });
    EXPECT_NE(message.find("wood.png"), string::npos) << message;
}

// --------------------------------------------------------------------- glTF

TEST_F(ModelFileTest, GltfPlacesItsPartsAndHasColors)
{
    // The second node is in the first one, and is moved, doubled and mirrored
    auto file = write("a.gltf", gltf(R"([{"children": [1], "translation": [10, 0, 0]}, {"mesh": 0, "translation": [0, 1, 0], "scale": [-2, 2, 2]}])",
                                     R"({"pbrMetallicRoughness": {"baseColorFactor": [1, 0.2140411, 0, 1]}})"));
    auto parts = readModelFile(file).parts;
    ASSERT_EQ(parts.size(), 1u);
    auto& corners = parts[0].triangles.vertices;
    ASSERT_EQ(corners.size(), 3u);
    std::vector<Vec3d> places;
    for (auto& corner : corners) {
        expectColor(corner.color, 1, 0.5, 0); // half as bright on the screen is a fifth of the light
        expectNear(Vec3d{corner.normal.x, corner.normal.y, corner.normal.z}, {0, 0, -1});
        places.push_back({corner.pos.x, corner.pos.y, corner.pos.z});
    }
    std::ranges::sort(places, {}, [](Vec3d p) { return p.x * 10 + p.y; });
    expectNear(places[0], {-10, 1, 0});
    expectNear(places[1], {-10, 3, 0});
    expectNear(places[2], {-6, 1, 0});
    // Its front is where its normal is
    Vec3d front = crossProduct(Vec3d(corners[1].pos - corners[0].pos), Vec3d(corners[2].pos - corners[0].pos));
    EXPECT_LT(front.z, 0);
}

TEST_F(ModelFileTest, GltfHasMaterials)
{
    auto partOf = [&](const string& material, const string& extra = "") {
        return std::move(readModelFile(write("a.gltf", gltf(R"([{"mesh": 0}])", material, extra))).parts.at(0));
    };
    auto part = partOf(R"({"pbrMetallicRoughness": {"roughnessFactor": 0.25, "metallicFactor": 0}})");
    EXPECT_EQ(part.roughness, 0.25);
    EXPECT_EQ(part.metal, 0);
    part = partOf(R"({"pbrMetallicRoughness": {}})"); // the format says that both are 1 then
    EXPECT_EQ(part.roughness, 1);
    EXPECT_EQ(part.metal, 1);
    part = partOf("{}");
    EXPECT_FALSE(part.roughness);
    EXPECT_FALSE(part.metal);
}

TEST_F(ModelFileTest, GltfHasMaps)
{
    writePicture("wood.png");
    writePicture("rust.png");
    const Color lean(204, 128, 230); // to the right
    ASSERT_TRUE(stbi_write_png((folder / "bumps.png").string().c_str(), 1, 1, 4, &lean, 4));
    const string files = R"(, "extensionsUsed": ["KHR_texture_transform"], "textures": [{"source": 0}, {"source": 1}, {"source": 2}],
                             "images": [{"uri": "wood.png"}, {"uri": "rust.png"}, {"uri": "bumps.png"}])";
    auto read = [&](const string& material) { return readModelFile(write("a.gltf", gltf(R"([{"mesh": 0}])", material, files))); };
    const string all = R"({"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "roughnessFactor": 0.5,
                          "metallicRoughnessTexture": {"index": 1}}, "normalTexture": {"index": 2}})";
    auto model = read(all);
    ASSERT_EQ(model.pictures.size(), 3u);
    auto& part = model.parts.at(0);
    EXPECT_EQ(fs::path(model.pictures.at(part.picture.value()).file), folder / "wood.png");
    EXPECT_EQ(model.pictures.at(part.roughnessAndMetal.value()).data->width, 3);
    EXPECT_EQ(model.pictures.at(part.bumps.value()).data->pixels[0], lean);
    EXPECT_EQ(part.roughness, 0.5);
    EXPECT_EQ(part.metal, 1);

    // They're drawn, and one picture can have the roughness and the metal
    copyFonts();
    CanvasRenderer canvas{backend};
    Object3d object{Model::load(loader, (folder / "a.gltf").string())};
    canvas.beginFrame(200, 100);
    object.draw(canvas);
    canvas.endFrame();
    auto maps = backend.frame.draws3d.at(0).maps;
    EXPECT_EQ(backend.textures.at(maps.bumps).pixels[0], 204);
    EXPECT_EQ(backend.textures.at(maps.roughness).pixels[1], 0); // the first pixel is red
    EXPECT_EQ(maps.metal, maps.roughness);

    // The file can make bumps lower. Half of 0.6 / 0.8 is 0.351 / 0.936.
    model = read(R"({"normalTexture": {"index": 2, "scale": 0.5}})");
    ASSERT_EQ(model.pictures.size(), 1u);
    EXPECT_NEAR(model.pictures[0].data->pixels[0].r, 172, 1);
    EXPECT_NEAR(model.pictures[0].data->pixels[0].g, 128, 1);
    EXPECT_NEAR(model.pictures[0].data->pixels[0].b, 247, 1);

    // Without a color picture, another one says where the corners are in it
    model = read(R"({"normalTexture": {"index": 2, "extensions": {"KHR_texture_transform": {"scale": [3, 3]}}}})");
    EXPECT_TRUE(model.parts.at(0).bumps);
    EXPECT_FALSE(model.parts.at(0).picture);
    EXPECT_FLOAT_EQ(model.parts.at(0).triangles.vertices.at(1).uv.x, 3);
}

TEST_F(ModelFileTest, GltfLeavesOutMapsThatDontWork)
{
    writePicture("wood.png");
    writePicture("rust.png");
    auto partOf = [&](const string& material, const string& map) {
        const string files = R"(, "extensionsUsed": ["KHR_texture_transform"], "textures": [{"source": 0}, {"source": 1}],
                                 "images": [{"uri": "wood.png"}, {"uri": ")" + map + "\"}]";
        return std::move(readModelFile(write("a.gltf", gltf(R"([{"mesh": 0}])", material, files))).parts.at(0));
    };
    write("bad.png", "not a picture");
    const string material = R"({"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 1}},
                               "normalTexture": {"index": 1}})";
    EXPECT_TRUE(partOf(material, "rust.png").bumps);
    for (const char* file : {"missing.png", "bad.png"}) {
        auto part = partOf(material, file);
        EXPECT_TRUE(part.picture) << file;
        EXPECT_FALSE(part.bumps) << file;
        EXPECT_FALSE(part.roughnessAndMetal) << file;
        EXPECT_FALSE(part.roughness) << file; // the numbers alone would say that it's all metal
        EXPECT_FALSE(part.metal) << file;
    }
    // This one lies on the surface in another way than the color
    auto part = partOf(R"({"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}},
                          "normalTexture": {"index": 1, "extensions": {"KHR_texture_transform": {"scale": [3, 3]}}}})", "rust.png");
    EXPECT_FALSE(part.bumps);
    EXPECT_FLOAT_EQ(part.triangles.vertices.at(1).uv.x, 1);
}

TEST_F(ModelFileTest, GltfSaysWhatIsCutOut)
{
    writePicture("wood.png");
    auto cutOutOf = [&](const string& alpha, bool hasPicture = true) {
        const string picture = hasPicture ? R"("pbrMetallicRoughness": {"baseColorTexture": {"index": 0}})" : R"("name": "plain")";
        auto file = write("a.gltf", gltf(R"([{"mesh": 0}])", "{" + picture + alpha + "}", R"(, "textures": [{"source": 0}], "images": [{"uri": "wood.png"}])"));
        return readModelFile(file).parts.at(0).cutOut;
    };
    EXPECT_EQ(cutOutOf(""), 0);
    EXPECT_EQ(cutOutOf(R"(, "alphaMode": "BLEND")"), 0);
    EXPECT_EQ(cutOutOf(R"(, "alphaMode": "MASK")"), 0.5);
    EXPECT_EQ(cutOutOf(R"(, "alphaMode": "MASK", "alphaCutoff": 0.25)"), 0.25);
    EXPECT_EQ(cutOutOf(R"(, "alphaMode": "MASK")", false), 0);
}

TEST_F(ModelFileTest, CutOutsReachTheBackEnd)
{
    copyFonts();
    backend.allowsCutOuts = true;
    CanvasImageLoader images{backend};
    CanvasRenderer    canvas{backend};
    Image             leaf{images, 1, 1, std::vector<Color>{Color(0, 200, 0, 100)}, true};
    Object3d          object{Model::box(loader, {1, 1, 1}, Material{.picture = leaf, .isCutOut = true})};
    canvas.beginFrame(200, 100);
    object.draw(canvas);
    canvas.endFrame();
    ASSERT_EQ(backend.frame.draws3d.size(), 1u);
    EXPECT_TRUE(backend.frame.draws3d[0].isCutOut);
    EXPECT_EQ(backend.frame.instances.at(0).cutOut, 0.5f);
}

TEST_F(ModelFileTest, GltfPartsShareTheirPictures)
{
    writePicture("wood.png");
    string text = gltf(R"([{"mesh": 0}])", R"({"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "roughnessFactor": 0.25}},
                                              {"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "roughnessFactor": 0.75}})",
                       R"(, "textures": [{"source": 0}], "images": [{"uri": "wood.png"}])");
    const string only = R"("material": 0})";
    text.replace(text.find(only), only.size(), only + R"(, {"attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "material": 1})");
    auto file = write("a.gltf", text);
    EXPECT_EQ(readModelFile(file).parts.size(), 2u);
    auto model = Model::load(loader, file);
    EXPECT_EQ(backend.meshes.size(), 2u);
    EXPECT_EQ(backend.textures.size(), 1u);
}

TEST_F(ModelFileTest, GltfPartsWithDifferentMaterialsStayApart)
{
    string text = gltf(R"([{"mesh": 0}])", R"({"pbrMetallicRoughness": {"roughnessFactor": 0.25, "metallicFactor": 0}},
                                              {"pbrMetallicRoughness": {"roughnessFactor": 0.75, "metallicFactor": 0}},
                                              {"pbrMetallicRoughness": {"roughnessFactor": 0.25, "metallicFactor": 1}},
                                              {"pbrMetallicRoughness": {"roughnessFactor": 0.25, "metallicFactor": 0}})");
    const string only = R"("material": 0})";
    string       more = only;
    for (int material = 1; material < 4; material++) {
        more += R"(, {"attributes": {"POSITION": 0}, "material": )" + std::to_string(material) + "}";
    }
    text.replace(text.find(only), only.size(), more);
    string file = write("a.gltf", text);
    auto parts = readModelFile(file).parts;
    ASSERT_EQ(parts.size(), 3u);
    EXPECT_EQ(parts[0].triangles.indices.size(), 6u); // the first and the last one
    EXPECT_EQ(parts[1].roughness, 0.75);
    EXPECT_EQ(parts[2].metal, 1);

    // Each is drawn as the file says, unless the object says something else
    copyFonts();
    CanvasRenderer canvas{backend};
    Object3d       object{Model::load(loader, file)};
    auto materials = [&] {
        canvas.beginFrame(200, 100);
        object.draw(canvas);
        canvas.endFrame();
        std::vector<std::pair<float, float>> result;
        for (const auto& instance : backend.frame.instances) {
            result.emplace_back(instance.roughness, instance.metal);
        }
        return result;
    };
    using Materials = std::vector<std::pair<float, float>>;
    EXPECT_EQ(materials(), (Materials{{0.25f, 0.0f}, {0.75f, 0.0f}, {0.25f, 1.0f}}));
    object.roughness = 0.5;
    EXPECT_EQ(materials(), (Materials{{0.5f, 0.0f}, {0.5f, 0.0f}, {0.5f, 1.0f}}));
    object.metal = 0;
    EXPECT_EQ(materials(), (Materials{{0.5f, 0.0f}, {0.5f, 0.0f}, {0.5f, 0.0f}}));
}

TEST_F(ModelFileTest, GltfShowsBothSidesOnlyIfItSaysSo)
{
    auto file = write("a.gltf", gltf(R"([{"mesh": 0}])", R"({"doubleSided": true})"));
    auto parts = readModelFile(file).parts;
    ASSERT_EQ(parts[0].triangles.vertices.size(), 6u);
    EXPECT_FLOAT_EQ(parts[0].triangles.vertices[0].normal.z, -1);
    EXPECT_FLOAT_EQ(parts[0].triangles.vertices[3].normal.z, 1);
}

TEST_F(ModelFileTest, GltfReadsPicturesInsideAndBesideIt)
{
    writePicture("my wood.png");
    std::ifstream stream(folder / "my wood.png", std::ios::binary);
    string png{std::istreambuf_iterator<char>(stream), {}};
    const string material = R"({"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}})";
    auto images = [](const string& uri) { return R"(, "textures": [{"source": 0}], "images": [{"uri": ")" + uri + "\"}]"; };

    auto model = readModelFile(write("inside.gltf", gltf(R"([{"mesh": 0}])", material, images("data:image/png;base64," + base64(png)))));
    ASSERT_EQ(model.parts.size(), 1u);
    ASSERT_EQ(model.pictures.size(), 1u);
    EXPECT_EQ(model.parts[0].picture, 0u);
    ASSERT_TRUE(model.pictures[0].data);
    EXPECT_EQ(model.pictures[0].data->width, 3);
    EXPECT_EQ(model.pictures[0].data->height, 2);
    EXPECT_EQ(model.pictures[0].data->pixels[1], GREEN);
    EXPECT_EQ(model.pictures[0].data->pixels[5], YELLOW);
    EXPECT_FLOAT_EQ(model.parts[0].triangles.vertices[0].uv.y, 1);

    model = readModelFile(write("beside.gltf", gltf(R"([{"mesh": 0}])", material, images("my%20wood.png"))));
    ASSERT_EQ(model.parts.size(), 1u);
    ASSERT_EQ(model.pictures.size(), 1u);
    EXPECT_FALSE(model.pictures[0].data);
    EXPECT_EQ(fs::path(model.pictures[0].file), folder / "my wood.png");
}

TEST_F(ModelFileTest, GltfWithBonesStandsWhereItsBonesAre)
{
    // The bone is at 3, 7, 0, and the skin was made with it at 0, 5, 0. The mesh's own place doesn't count.
    auto parts = readModelFile(write("a.gltf", gltf(R"([{"children": [1, 2]}, {"mesh": 0, "skin": 0, "translation": [100, 0, 0]}, {"translation": [3, 7, 0]}])",
                                                    "{}", R"(, "skins": [{"joints": [2], "inverseBindMatrices": 3}])", true))).parts;
    auto pos = parts.at(0).triangles.vertices.at(1).pos; // 2, 0, 0
    expectNear(Vec3d{pos.x, pos.y, pos.z}, {-5, 2, 0});
}

TEST_F(ModelFileTest, GltfWithAnimationsKeepsItsBones)
{
    auto [parts, pictures, skeleton] = readModelFile(write("a.gltf", animatedGltf()));
    ASSERT_TRUE(skeleton);
    ASSERT_EQ(skeleton->animations.size(), 1u);
    EXPECT_EQ(skeleton->animations[0].name, "Slide");
    EXPECT_EQ(skeleton->animations[0].length, 1);
    EXPECT_EQ(skeleton->bones.size(), 2u);

    ASSERT_EQ(parts.size(), 1u);
    EXPECT_TRUE(parts[0].triangles.indices.empty());
    ASSERT_EQ(parts[0].skinned.vertices.size(), 6u);

    // It's turned half around at the end, so left is right
    auto corner = [&](int i, const Skeleton::Pose& pose) { return bend(parts[0].skinned.vertices[i], skeleton->matrices(pose)); };
    auto rest = skeleton->rest;
    auto end = skeleton->poseAt(0, 1);
    expectNear(Vec3d{corner(1, rest).pos}, {-5, 2, 0});
    expectNear(Vec3d{corner(1, end).pos}, {-6, 0, 0});
    expectNear(Vec3d{corner(3, rest).pos}, {-3, 8, 0});
    expectNear(Vec3d{corner(3, end).pos}, {-4, 6, 0});

    // The mirrored one still has its front in front
    Vec3d a{corner(3, rest).pos};
    Vec3d side = crossProduct(Vec3d{corner(4, rest).pos} - a, Vec3d{corner(5, rest).pos} - a);
    EXPECT_LT(side.z, 0);
    EXPECT_LT(corner(3, rest).normal.z, 0);
}

TEST_F(ModelFileTest, SaysWhatIsWrong)
{
    auto message = [&](const string& file) { return messageOf([&] { readModelFile(file); }); };
    EXPECT_NE(message("robot.glb").find("Could not find the model file robot.glb"), string::npos);
    EXPECT_NE(message(write("a.fbx", "x")).find(".glb"), string::npos);
    EXPECT_NE(message(write("a.glb", "not a model")).find("damaged"), string::npos);
    EXPECT_NE(message(write("a.obj", "v 0 0 0\n")).find("no triangles"), string::npos);
    EXPECT_NE(message(write("b.gltf", R"({"asset": {"version": "2.0"}, "buffers": [{"byteLength": 4, "uri": "b.bin"}]})")).find(".bin"), string::npos);
    EXPECT_NE(message(write("c.gltf", R"({"asset": {"version": "2.0"}, "extensionsRequired": ["KHR_draco_mesh_compression"]})")).find("compressed"),
              string::npos);
}

// -------------------------------------------------------------------- Model

TEST_F(ModelFileTest, ModelIsCenteredResizedAndTurned)
{
    writePicture("wood.png");
    write("a.mtl", "newmtl wood\nmap_Kd wood.png\nnewmtl plain\nKd 0 0 1\n");
    auto file = write("a.obj", "mtllib a.mtl\nv 10 0 0\nv 14 0 0\nv 14 2 0\nv 10 2 1\nusemtl wood\nf 1 2 3\nusemtl plain\nf 1 3 4\n");
    expectNear(Model::load(loader, file).size(), {4, 2, 1});
    Model model = Model::load(loader, file, 2);
    expectNear(model.size(), {2, 1, 0.5});
    expectNear(model.turned(std::numbers::pi / 2).size(), {0.5, 1, 2});
    EXPECT_THROW(Model::load(loader, file, 0), std::invalid_argument);

    auto last = std::prev(backend.meshes.end())->second.vertices;
    EXPECT_EQ(last.size(), 3u);
    expectNear(Vec3d{last[0].pos.x, last[0].pos.y, last[0].pos.z}, {1, -0.5, 0.25});
}

// What get returns has to be the same as what load returns, even when it takes several frames
TEST_F(ModelFileTest, StartLoadingGivesTheSameModel)
{
    std::vector<Color> pixels;
    for (int i = 0; i < 1200 * 1100; i++) { // 5 MB, which is more than fits in a frame
        pixels.emplace_back(i % 251, i % 241, i % 239);
    }
    ASSERT_TRUE(stbi_write_png((folder / "large.png").string().c_str(), 1200, 1100, 4, pixels.data(), 4800));
    writePicture("wood.png");
    write("a.mtl", "newmtl large\nmap_Kd large.png\nnewmtl plain\nKd 0 0 1\nnewmtl wood\nmap_Kd wood.png\n");
    auto file = write("a.obj", "mtllib a.mtl\nv 10 0 0\nv 14 0 0\nv 14 2 0\nv 10 2 1\n"
                               "usemtl large\nf 1 2 3\nusemtl plain\nf 1 3 4\nusemtl wood\nf 1 2 4\n");
    auto animated = write("a.gltf", animatedGltf());

    auto drawAll = [&](const std::vector<Model>& models) {
        CanvasRenderer canvas{backend};
        canvas.beginFrame(40, 30);
        mat4x4 here;
        mat4x4_identity(here);
        for (const Model& model : models) {
            model.draw(canvas, here);
        }
        canvas.endFrame();
        return backend.frame;
    };
    auto cornersOf = [&](MeshId mesh) {
        std::vector<Vec3d> corners;
        if (backend.skinnedMeshes.contains(mesh)) {
            for (const auto& vertex : backend.skinnedMeshes.at(mesh)) {
                corners.emplace_back(vertex.corner.pos);
            }
        }
        else {
            for (const auto& vertex : backend.meshes.at(mesh).vertices) {
                corners.emplace_back(vertex.pos);
            }
        }
        return corners;
    };
    copyFonts(); // for the canvas

    std::vector<Model> expected{Model::load(loader, file), Model::load(loader, file, 2), Model::load(loader, animated, 4, "Slide")};
    std::vector<Loading<Model>> loadings{Model::startLoading(loader, file), Model::startLoading(loader, file, 2),
                                         Model::startLoading(loader, animated, 4, "Slide")};
    EXPECT_EQ(loader.numLoading(), 3);
    int numFrames = 0;
    while (loader.numLoading() > 0) {
        size_t numMeshes = backend.meshes.size();
        loader.background()->sendSome();
        numFrames += backend.meshes.size() > numMeshes;
    }
    EXPECT_GE(numFrames, 2);

    std::vector<Model> loaded;
    for (const auto& loading : loadings) {
        ASSERT_TRUE(loading.isReady());
        loaded.push_back(loading.get());
    }
    for (size_t i = 0; i < loaded.size(); i++) {
        expectNear(loaded[i].size(), expected[i].size());
        EXPECT_EQ(loaded[i].animations(), expected[i].animations());

        auto a = drawAll({expected[i]});
        auto b = drawAll({loaded[i]});
        ASSERT_EQ(a.draws3d.size(), i < 2 ? 3u : 1u);
        ASSERT_EQ(b.draws3d.size(), a.draws3d.size());
        EXPECT_EQ(b.bones, a.bones);
        auto hasPicture = [](const CanvasDraw3d& draw) { return draw.texture != NoTexture; };
        EXPECT_EQ(std::ranges::count_if(a.draws3d, hasPicture), i < 2 ? 2 : 1); // the plain part has none
        for (size_t k = 0; k < a.draws3d.size(); k++) {
            EXPECT_NE(b.draws3d[k].mesh, a.draws3d[k].mesh);
            auto corners = cornersOf(a.draws3d[k].mesh);
            auto others = cornersOf(b.draws3d[k].mesh);
            ASSERT_EQ(corners.size(), i < 2 ? 3u : 6u);
            ASSERT_EQ(others.size(), corners.size());
            for (size_t v = 0; v < corners.size(); v++) {
                expectNear(others[v], corners[v]);
            }
            ASSERT_EQ(b.draws3d[k].texture == NoTexture, a.draws3d[k].texture == NoTexture);
            if (a.draws3d[k].texture != NoTexture) {
                EXPECT_TRUE(backend.textures.at(b.draws3d[k].texture).pixels == backend.textures.at(a.draws3d[k].texture).pixels);
            }
        }
    }
}

TEST_F(ModelFileTest, StartLoadingSendsLargeMeshesInDifferentFrames)
{
    write("a.mtl", "newmtl wood\nmap_Kd wood.png\nnewmtl plain\nKd 0 0 1\n");
    writePicture("wood.png");
    string triangles;
    string corners;
    for (int i = 0; i < 30000; i++) { // 4.3 MB
        corners += "v " + std::to_string(i) + " 0 0\nv 1 0 1\nv 1 1 0\n";
        triangles += "f " + std::to_string(3 * i + 1) + " " + std::to_string(3 * i + 2) + " " + std::to_string(3 * i + 3) + "\n";
    }
    auto loading = Model::startLoading(loader, write("a.obj", "mtllib a.mtl\n" + corners + "usemtl wood\n" + triangles + "usemtl plain\n" + triangles));
    while (backend.meshes.empty()) {
        loader.background()->sendSome();
    }
    EXPECT_EQ(backend.meshes.size(), 1u);
    EXPECT_FALSE(loading.isReady());
    loader.background()->sendSome();
    EXPECT_EQ(backend.meshes.size(), 2u);
    EXPECT_TRUE(loading.isReady());
}

TEST_F(ModelFileTest, StartLoadingSaysWhatIsWrong)
{
    auto file = write("a.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nf 1 2 3\n");
    EXPECT_THROW(Model::startLoading(loader, file, 0), std::invalid_argument) << "it doesn't need the file for this";
    EXPECT_EQ(loader.numLoading(), 0);

    auto missing = Model::startLoading(loader, "robot.glb");
    EXPECT_EQ(messageOf([&] { missing.get(); }), messageOf([&] { Model::load(loader, "robot.glb"); }));
    EXPECT_NE(messageOf([&] { missing.get(); }).find("robot.glb"), string::npos);
    EXPECT_THROW(Model::startLoading(loader, file, 4, "Walk").get(), std::invalid_argument);

    write("bad.png", "not a picture");
    write("a.mtl", "newmtl wood\nmap_Kd bad.png\n");
    auto noPicture = Model::startLoading(loader, write("b.obj", "mtllib a.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nusemtl wood\nf 1 2 3\n"));
    EXPECT_NE(messageOf([&] { noPicture.get(); }).find("bad.png"), string::npos);
}

TEST_F(ModelFileTest, ObjectsPlayAnimations)
{
    copyFonts();
    CanvasRenderer canvas{backend};

    auto  file = write("a.gltf", animatedGltf());
    Model model = Model::load(loader, file);
    EXPECT_EQ(model.animations(), std::vector<string>{"Slide"});
    expectNear(model.size(), {6, 8, 0}); // from -1 to 5, and from 2 to 10

    // The start of the animation brings the second triangle to the same place relative to the bone
    Model small = Model::load(loader, file, 4, "Slide");
    expectNear(small.size(), {3, 4, 0});
    EXPECT_THROW(Model::load(loader, file, 4, "Walk"), std::invalid_argument);
    EXPECT_THROW(Model::load(loader, write("b.gltf", gltf(R"([{"mesh": 0}])", "{}")), 4, "Slide"), std::invalid_argument);

    Object3d still{small};
    Object3d moving{small};
    moving.play("Slide");
    moving.animationSpeed = 0.5;
    moving.update(0.5);
    Object3d copy = moving; // goes its own way from here
    copy.update(1, {});

    canvas.beginFrame(40, 30);
    mat4x4 here;
    mat4x4_identity(here);
    model.draw(canvas, here);
    still.draw(canvas);
    moving.draw(canvas);
    copy.draw(canvas);
    canvas.endFrame();
    ASSERT_EQ(backend.frame.draws3d.size(), 2u); // the last three are copies of the same mesh
    auto& instances = backend.frame.instances;
    ASSERT_EQ(instances.size(), 4u);
    auto boneOf = [&](int i) { return column(backend.frame.bones.at(instances[i].firstBone), 3); };
    expectNear(boneOf(2) - boneOf(1), {-0.5, 0, 0}); // a quarter of the way, at half the size
    expectNear(boneOf(3) - boneOf(1), {-1.5, 0, 0});
}

// ------------------------------------------------------------ flat pictures

// 1000 leaves of 0.5 by 0.5 in a box, which is red on the side of positive z and blue on the other one. The leaf has
// a hole on its right half.
static ModelFile leafyBox(double cutOut = 0.5)
{
    ModelFile model;
    ModelPart& part = model.parts.emplace_back();
    part.cutOut = cutOut;
    part.picture = 0;
    for (int i = 0; i < 1000; i++) {
        const double x = -2 + 0.5 * (i % 8);
        const double y = -4 + 0.5 * (i / 8 % 16);
        const bool   isFront = i % 128 < 64 != (i / 128 % 2 == 0);
        const double z = isFront ? 1 : -1;
        const auto   first = static_cast<uint32_t>(part.triangles.vertices.size());
        for (auto [u, v] : {std::pair{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}}) {
            part.triangles.vertices.push_back(Vertex3dUV{Vec3d{x + 0.5 * u, y + 0.5 * (1 - v), z}, Vec3d{0, 0, z}, isFront ? RED : BLUE, Vec2f{u, v}});
        }
        for (uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) {
            part.triangles.indices.push_back(first + corner);
        }
    }
    PictureData picture;
    picture.width = 2;
    picture.height = 1;
    picture.pixels.reset(static_cast<Color*>(std::malloc(2 * sizeof(Color))));
    picture.pixels[0] = WHITE;
    picture.pixels[1] = Color(255, 255, 255, 0);
    model.pictures.push_back({"", std::move(picture)});
    return model;
}

TEST(FlatPicturesTest, ShowAModelFromEachSide)
{
    auto model = leafyBox();
    auto flat = takeFlatPictures(model.parts, model.pictures);
    ASSERT_TRUE(flat);
    EXPECT_GE(flat->radius, std::hypot(2, 1));
    const int size = flat->colors.width / 4;
    // x goes from -1 to 1 and y up, both as parts of the card
    auto at = [&](const PictureData& picture, int number, double x, double y) {
        const int column = static_cast<int>((number % 4 + 0.5 + 0.5 * x) * size);
        const int row = static_cast<int>((number / 4 + 0.5 - 0.5 * y) * size);
        return picture.pixels[row * picture.width + column];
    };
    // In the left half of a leaf, which is at the right from behind
    const double leaf = 0.125 / flat->radius;
    EXPECT_EQ(at(flat->colors, 0, leaf, 0.1), RED);
    EXPECT_EQ(at(flat->colors, 8, -leaf, 0.1), BLUE);
    EXPECT_EQ(at(flat->colors, 0, 3 * leaf, 0.1).a, 0);
    EXPECT_EQ(at(flat->colors, 0, 0.95, 0.1).a, 0); // next to the box
    EXPECT_EQ(at(flat->colors, 4, 0, 0.1).a, 0);    // flat leaves can't be seen from the side

    for (int number : {0, 8}) {
        const Color bump = at(flat->bumps, number, number == 0 ? leaf : -leaf, 0.1);
        EXPECT_NEAR(bump.r, 128, 1);
        EXPECT_NEAR(bump.g, 128, 1);
        EXPECT_EQ(bump.b, 255);
        EXPECT_NEAR(bump.a, 255 * (0.5 + 0.5 / flat->radius), 1); // 1 in front of the middle
    }
}

TEST(FlatPicturesTest, AreOnlyForLargeTrees)
{
    auto solid = leafyBox(0);
    EXPECT_FALSE(takeFlatPictures(solid.parts, solid.pictures));
    auto small = leafyBox();
    small.parts[0].triangles.indices.resize(300);
    EXPECT_FALSE(takeFlatPictures(small.parts, small.pictures));
}

TEST_F(ModelFileTest, FarCopiesOfATreeAreFlatPictures)
{
    copyFonts();
    backend.allowsCutOuts = true;
    writePicture("leaf.png");
    string       text = gltf(R"([{"mesh": 0}])", R"({"alphaMode": "MASK", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}})",
                             R"(, "textures": [{"source": 0}], "images": [{"uri": "leaf.png"}])");
    const string triangle = R"({"attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "material": 0})";
    string       more = triangle;
    for (int i = 1; i < 600; i++) {
        more += ", " + triangle;
    }
    ASSERT_NE(text.find(triangle), string::npos);
    text.replace(text.find(triangle), triangle.size(), more);
    Model model = Model::load(loader, write("tree.gltf", text));
    EXPECT_EQ(model.size().x, 2); // the card is larger

    CanvasRenderer canvas{backend};
    auto numCards = [&](auto draw) {
        canvas.beginFrame(400, 200);
        canvas.setCameraParams({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 10000);
        draw();
        canvas.endFrame();
        EXPECT_EQ(backend.frame.draws3d.size(), 1u);
        EXPECT_EQ(backend.frame.instances.size(), 1u);
        return std::ranges::count_if(backend.frame.instances, [](const auto& instance) { return instance.cardRadius > 0; });
    };
    for (double distance : {1.5, 2000.0}) {
        ModelCopies copies(model);
        copies.add({0, 0, -distance});
        EXPECT_EQ(numCards([&] { copies.draw(canvas); }), distance > 100 ? 1 : 0);
        Object3d object{model, {0, 0, -distance}};
        EXPECT_EQ(numCards([&] { object.draw(canvas); }), 0);
    }
}
