#include "expectnear.h"
#include "modelfile.h"
#include "object3d.h"
#include "softwarebackend.h"
#include "stb_image_write.h"
#include "testloader.h"

#include <algorithm>
#include <bit>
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
                       + bytesOf(std::vector<uint8_t>(12, 0));                        // bone numbers, 12
        string bones = hasBones ? R"(, "JOINTS_0": 4, "WEIGHTS_0": 2)" : "";
        return R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": )" + nodes
               + R"(, "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1)" + bones
               + R"(}, "material": 0}]}], "materials": [)" + material + "]" + extra
               + R"(, "accessors": [
                     {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [2, 1, 0]},
                     {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC2"},
                     {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"},
                     {"bufferView": 3, "componentType": 5126, "count": 1, "type": "MAT4"},
                     {"bufferView": 4, "componentType": 5121, "count": 3, "type": "VEC4"}],
                   "bufferViews": [
                     {"buffer": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 24},
                     {"buffer": 0, "byteOffset": 60, "byteLength": 48}, {"buffer": 0, "byteOffset": 108, "byteLength": 64},
                     {"buffer": 0, "byteOffset": 172, "byteLength": 12}],
                   "buffers": [{"byteLength": )"
               + std::to_string(bytes.size()) + R"(, "uri": "data:application/octet-stream;base64,)" + base64(bytes) + R"("}]})";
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
                                                "usemtl red\nf 1 2 3\nusemtl green\nf 1 3 4\n"));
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

TEST_F(ModelFileTest, ObjFindsItsPicture)
{
    writePicture("wood.png");
    write("a.mtl", "newmtl wood\nKd 0 0 0\nmap_Kd C:\\Users\\someone\\wood.png\nnewmtl plain\nKd 0 0 1\n");
    auto file = write("a.OBJ", "mtllib a.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 0.75\n"
                               "usemtl wood\nf 1/1 2/2 3/3\nusemtl plain\nf 1 2 3 4\n");
    auto parts = readModelFile(file);
    ASSERT_EQ(parts.size(), 2u);
    EXPECT_EQ(fs::path(parts[0].pictureFile), folder / "wood.png");
    expectColor(parts[0].triangles.vertices[2].color, 1, 1, 1);
    EXPECT_FLOAT_EQ(parts[0].triangles.vertices[2].uv.y, 0.25f); // from the top
    EXPECT_EQ(parts[1].pictureFile, "");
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
    auto parts = readModelFile(file);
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

TEST_F(ModelFileTest, GltfShowsBothSidesOnlyIfItSaysSo)
{
    auto file = write("a.gltf", gltf(R"([{"mesh": 0}])", R"({"doubleSided": true})"));
    auto parts = readModelFile(file);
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

    auto parts = readModelFile(write("inside.gltf", gltf(R"([{"mesh": 0}])", material, images("data:image/png;base64," + base64(png)))));
    ASSERT_EQ(parts.size(), 1u);
    ASSERT_TRUE(parts[0].picture);
    EXPECT_EQ(parts[0].picture->width, 3);
    EXPECT_EQ(parts[0].picture->height, 2);
    EXPECT_EQ(parts[0].picture->pixels[1], GREEN);
    EXPECT_EQ(parts[0].picture->pixels[5], YELLOW);
    EXPECT_FLOAT_EQ(parts[0].triangles.vertices[0].uv.y, 1);

    parts = readModelFile(write("beside.gltf", gltf(R"([{"mesh": 0}])", material, images("my%20wood.png"))));
    ASSERT_EQ(parts.size(), 1u);
    EXPECT_FALSE(parts[0].picture);
    EXPECT_EQ(fs::path(parts[0].pictureFile), folder / "my wood.png");
}

TEST_F(ModelFileTest, GltfWithBonesStandsWhereItsBonesAre)
{
    // The bone is at 3, 7, 0, and the skin was made with it at 0, 5, 0. The mesh's own place doesn't count.
    auto parts = readModelFile(write("a.gltf", gltf(R"([{"children": [1, 2]}, {"mesh": 0, "skin": 0, "translation": [100, 0, 0]}, {"translation": [3, 7, 0]}])",
                                                    "{}", R"(, "skins": [{"joints": [2], "inverseBindMatrices": 3}])", true)));
    auto pos = parts.at(0).triangles.vertices.at(1).pos; // 2, 0, 0
    expectNear(Vec3d{pos.x, pos.y, pos.z}, {-5, 2, 0});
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
