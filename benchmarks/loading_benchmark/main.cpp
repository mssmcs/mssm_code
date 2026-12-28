// Loads a large picture and a large model, first in the background and then at once, and shows how
// long the frames take. See ../README.md.
//
// vulkan_loading_benchmark uses this file too.

#include "game3d.h"
#include "graphics3d.h"
#include "stb_image_write.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;
using namespace mssm;
namespace fs = std::filesystem;

constexpr int NumParts = 8;    // of the model. Each has its own picture.
constexpr int NumSteps = 137;  // around each part, and from its top to its bottom
constexpr int LargeSize = 4096; // of the large picture
constexpr int PartSize = 2048;  // of the model's pictures

double wallMs()
{
    return chrono::duration<double, milli>(chrono::steady_clock::now().time_since_epoch()).count();
}

// A picture with a lot of detail, like a photo
void writePicture(const fs::path& file, int size, int seed)
{
    vector<Color> pixels(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int wave = static_cast<int>(60 * sin(x * 0.02 + seed) + 60 * cos(y * 0.03));
            int grain = (x * 7919 + y * 104729 + x * y) % 61;
            pixels[static_cast<size_t>(y) * size + x] = Color(130 + wave, 70 + grain + seed * 15, 190 - wave - grain / 2);
        }
    }
    if (!stbi_write_jpg(file.string().c_str(), size, size, 4, pixels.data(), 90)) {
        throw runtime_error("Could not write " + file.string());
    }
}

// Bumpy balls next to each other, in a .gltf file with a .bin file and pictures beside it
void writeModel(const fs::path& folder)
{
    constexpr int NumCorners = (NumSteps + 1) * (NumSteps + 1);
    constexpr int NumIndices = NumSteps * NumSteps * 6;

    ofstream bin(folder / "balls.bin", ios::binary);
    string   views;
    string   accessors;
    string   parts;
    string   materials;
    string   textures;
    string   images;
    size_t   numBytes = 0;
    auto     add = [&](const auto& values, const string& type, int componentType, int count, const string& extra) {
        size_t size = values.size() * sizeof(values[0]);
        string comma = numBytes > 0 ? "," : "";
        views += comma + format(R"({{"buffer":0,"byteOffset":{},"byteLength":{}}})", numBytes, size);
        accessors += comma + format(R"({{"bufferView":{},"componentType":{},"count":{},"type":"{}"{}}})",
                                    ranges::count(accessors, '{'), componentType, count, type, extra);
        bin.write(reinterpret_cast<const char*>(values.data()), static_cast<streamsize>(size));
        numBytes += size;
    };

    for (int part = 0; part < NumParts; part++) {
        vector<float>    positions;
        vector<float>    uvs;
        vector<uint32_t> indices;
        for (int down = 0; down <= NumSteps; down++) {
            for (int around = 0; around <= NumSteps; around++) {
                double u = static_cast<double>(around) / NumSteps;
                double v = static_cast<double>(down) / NumSteps;
                double radius = 1 + 0.03 * sin(u * 80) * sin(v * 60);
                double angle = u * 2 * numbers::pi;
                double ring = radius * sin(v * numbers::pi);
                positions.push_back(static_cast<float>(ring * cos(angle) + part % 4 * 2.4));
                positions.push_back(static_cast<float>(radius * cos(v * numbers::pi) + part / 4 * 2.4));
                positions.push_back(static_cast<float>(-ring * sin(angle)));
                uvs.push_back(static_cast<float>(u));
                uvs.push_back(static_cast<float>(v));
                if (down < NumSteps && around < NumSteps) {
                    auto corner = static_cast<uint32_t>(down * (NumSteps + 1) + around);
                    for (uint32_t next : {0, NumSteps + 1, 1, 1, NumSteps + 1, NumSteps + 2}) {
                        indices.push_back(corner + next);
                    }
                }
            }
        }
        int    first = part * 3;
        string comma = part > 0 ? "," : "";
        add(positions, "VEC3", 5126, NumCorners, R"(,"min":[-2,-2,-2],"max":[12,12,12])");
        add(uvs, "VEC2", 5126, NumCorners, "");
        add(indices, "SCALAR", 5125, NumIndices, "");
        parts += comma + format(R"({{"attributes":{{"POSITION":{},"TEXCOORD_0":{}}},"indices":{},"material":{}}})", first, first + 1, first + 2, part);
        materials += comma + format(R"({{"pbrMetallicRoughness":{{"baseColorTexture":{{"index":{}}}}}}})", part);
        textures += comma + format(R"({{"source":{}}})", part);
        images += comma + format(R"({{"uri":"ball{}.jpg"}})", part);
        writePicture(folder / format("ball{}.jpg", part), PartSize, part);
    }
    ofstream(folder / "balls.gltf") << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[)"
                                    << parts << R"(]}],"materials":[)" << materials << R"(],"textures":[)" << textures << R"(],"images":[)" << images
                                    << R"(],"accessors":[)" << accessors << R"(],"bufferViews":[)" << views
                                    << R"(],"buffers":[{"byteLength":)" << numBytes << R"(,"uri":"balls.bin"}]})";
}

int main()
{
    try {
        Graphics3d g("Loading benchmark", 1000, 700);
        g.setBackground(Color{40, 50, 80});
        g.setLightParams({20, 40, 50}, WHITE);
        g.setCameraParams({0, 3, 16}, {0, 0, 0}, {0, 1, 0}, 0.1, 200);

        const fs::path folder = fs::temp_directory_path() / "mssm_loading_benchmark";
        const string   pictureFile = (folder / "large.jpg").string();
        const string   modelFile = (folder / "balls.gltf").string();
        for (int i = 0; i < 3; i++) {
            g.draw();
            g.text({50, 60}, 24, "Making the files...");
        }
        fs::create_directories(folder);
        writePicture(folder / "large.jpg", LargeSize, 0);
        writeModel(folder);

        vector<string> lines{format("{} build. All times are in milliseconds.", BUILD_NAME),
                             format("{:<34} {:>6} {:>8} {:>8} {:>8}", "", "frames", "typical", "longest", "together")};
        cout << lines[0] << "\n" << lines[1] << endl;

        Object3d         box(Model::box(g, {2, 2, 2}, ORANGE), {0, 3, 0});
        vector<Object3d> loaded;
        bool             isOpen = true;
        double           lastFrame = wallMs();
        auto             drawFrame = [&] {
            box.turnLeft(0.03);
            box.draw(g);
            for (const Object3d& object : loaded) {
                object.draw(g);
            }
            isOpen = g.draw();
            double now = wallMs();
            double frame = now - lastFrame;
            lastFrame = now;
            return frame;
        };
        auto show = [&](const string& name, vector<double> frames) {
            double together = 0;
            for (double frame : frames) {
                together += frame;
            }
            ranges::sort(frames);
            lines.push_back(format("{:<34} {:>6} {:>8.1f} {:>8.1f} {:>8.0f}", name, frames.size(), frames[frames.size() / 2], frames.back(), together));
            cout << lines.back() << endl;
        };
        auto measure = [&](const string& name, auto goesOn) {
            vector<double> frames;
            while (isOpen && goesOn(frames.size())) {
                frames.push_back(drawFrame());
            }
            if (!frames.empty()) {
                show(name, frames);
            }
        };
        auto showPicture = [&](const Model& balls, const Image& picture) {
            loaded.emplace_back(balls, Vec3d{0, -2, 0});
            loaded.emplace_back(Model::box(g, {3, 3, 3}, picture), Vec3d{6, 3, 0});
        };

        for (int i = 0; i < 30; i++) {
            drawFrame();
        }
        measure("Before loading", [](size_t numFrames) { return numFrames < 120; });

        auto pictureLoading = Image::startLoading(g, pictureFile);
        auto ballsLoading = Model::startLoading(g, modelFile, 9);
        measure("While loading in the background", [&](size_t) { return g.numLoading() > 0; });
        if (isOpen) {
            showPicture(ballsLoading.get(), pictureLoading.get());
        }
        measure("The first frames that show it", [](size_t numFrames) { return numFrames < 10; });
        measure("Later frames that show it", [](size_t numFrames) { return numFrames < 120; });

        // The same without startLoading
        loaded.clear();
        for (int i = 0; i < 30; i++) {
            drawFrame();
        }
        if (isOpen) {
            Image picture(g, pictureFile);
            Model balls = Model::load(g, modelFile, 9);
            showPicture(balls, picture);
        }
        measure("Loading at once, and 10 frames", [](size_t numFrames) { return numFrames < 10; });
        fs::remove_all(folder);

        while (isOpen) {
            if (g.isDrawable()) {
                for (size_t i = 0; i < lines.size(); i++) {
                    // The font's letters have different widths, so each column has its own place
                    const string& line = lines[i];
                    if (i == 0) {
                        g.text({30, 40}, 22, line);
                        continue;
                    }
                    double y = 45 + 30.0 * i;
                    g.text({30, y}, 22, line.substr(0, 34));
                    g.text({430, y}, 22, line.substr(35, 6));
                    g.text({530, y}, 22, line.substr(42, 8));
                    g.text({650, y}, 22, line.substr(51, 8));
                    g.text({770, y}, 22, line.substr(60));
                }
            }
            drawFrame();
        }
    }
    catch (const exception& e) {
        cerr << "FATAL ERROR: " << e.what() << endl;
        return -1;
    }
    return 0;
}
