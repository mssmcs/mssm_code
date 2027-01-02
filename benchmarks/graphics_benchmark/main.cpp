// Draws a lot of each kind of thing, and shows how long a frame takes. See ../README.md.
//
// vulkan_benchmark uses this file too.

#include "game3d.h"
#include "graphics3d.h"
#include "modelshapes.h"
#include "stb_image_write.h"
#include "staticmesh.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef NOGDI
#define NOGDI // its TRANSPARENT would replace the color
#endif
#include <windows.h>
#else
#include <time.h>
#endif

using namespace std;
using namespace mssm;

constexpr int NumWarmUpFrames = 10; // the first frames make their buffers larger
constexpr int NumFrames = 30;

double wallMs()
{
    return chrono::duration<double, milli>(chrono::steady_clock::now().time_since_epoch()).count();
}

// How long this thread has worked, without the time it spent waiting
#ifdef _WIN32
double cpuCycles()
{
    ULONG64 cycles = 0;
    QueryThreadCycleTime(GetCurrentThread(), &cycles);
    return static_cast<double>(cycles);
}

double cpuMs()
{
    // Windows only counts time in steps of about 16 ms, but it counts cycles exactly
    static const double cyclesPerMs = [] {
        double wall = wallMs();
        double cycles = cpuCycles();
        while (wallMs() < wall + 100) {
        }
        return (cpuCycles() - cycles) / (wallMs() - wall);
    }();
    return cpuCycles() / cyclesPerMs;
}
#else
double cpuMs()
{
    timespec time{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time);
    return time.tv_sec * 1e3 + time.tv_nsec / 1e6;
}
#endif

double median(vector<double> values)
{
    ranges::sort(values);
    return values[values.size() / 2];
}

// A trunk, and leaves on small flat cards around it. The picture has the leaf in its left half and the bark in its right half.
Triangles treeTriangles()
{
    Triangles tree = cylinderTriangles(0.15, 3, WHITE);
    for (auto& vertex : tree.vertices) {
        vertex.pos.y += 1.5f;
        vertex.uv = Vec2f{0.75f, 0.5f};
    }
    for (int i = 0; i < 1500; i++) {
        // These numbers are spread evenly in a ball
        const double height = 1 - 2 * (i + 0.5) / 1500;
        const double angle = i * 2.4;
        const double around = sqrt(1 - height * height);
        const Vec3d  outward{around * cos(angle), height, around * sin(angle)};
        const Vec3d  center = Vec3d{0, 4, 0} + outward * (1 + i % 7 / 7.0);
        const Vec3d  across = Vec3d{cos(i * 1.3), 0.3 * sin(i * 0.7), sin(i * 1.3)} * 0.15;
        const Vec3d  up = Vec3d{0.5 * sin(i * 0.9), 1, 0.5 * cos(i * 1.1)} * 0.15;
        const auto   first = static_cast<uint32_t>(tree.vertices.size());
        tree.vertices.push_back({center - across - up, outward, WHITE, Vec2f{0, 1}});
        tree.vertices.push_back({center + across - up, outward, WHITE, Vec2f{0.5, 1}});
        tree.vertices.push_back({center + across + up, outward, WHITE, Vec2f{0.5, 0}});
        tree.vertices.push_back({center - across + up, outward, WHITE, Vec2f{0, 0}});
        for (uint32_t corner : {0, 1, 2, 0, 2, 3}) {
            tree.indices.push_back(first + corner);
        }
    }
    return tree;
}

Image leafImage(Graphics3d& g)
{
    Image image(g, 128, 64, Color(110, 80, 50), true);
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            const double along = (y - 32) / 30.0;
            const bool   isThere = abs(along) < 1 && abs(x - 32) < 18 * (1 - along * along);
            image.setPixel(x, y, isThere ? Color(60 + x, 130 + y, 40) : Color(60, 130, 40, 0));
        }
    }
    image.updatePixels();
    return image;
}

struct Scene {
    string           name;
    function<void()> draw;
};

// Blends four pictures, by how far a small one says that each part is
const char* const BlendingShader = R"(
@group(0) @binding(0) var smoothSampler: sampler;
@group(0) @binding(1) var paper: texture_2d<f32>;
@group(0) @binding(2) var ink: texture_2d<f32>;
@group(0) @binding(3) var paint: texture_2d<f32>;
@group(0) @binding(4) var flow: texture_2d<f32>;
@group(0) @binding(5) var state: texture_2d<f32>;

fn effect(uv: vec2f) -> vec4f {
    let tiles = textureSampleLevel(state, smoothSampler, uv * 0.8 + 0.1, 0.0);
    let speed = (textureSampleLevel(flow, smoothSampler, uv, 0.0).r - 0.5) * 0.6;
    let inkPart = smoothstep(0.36, 0.6, tiles.r + speed);
    let paintPart = smoothstep(0.38, 0.6, tiles.g + speed) * inkPart;
    let drawn = mix(textureSampleLevel(paper, smoothSampler, uv, 0.0), textureSampleLevel(ink, smoothSampler, uv, 0.0), inkPart);
    return mix(drawn, textureSampleLevel(paint, smoothSampler, uv, 0.0), paintPart);
}
)";

// One of each kind of thing, to see if two graphics libraries draw the same
void drawPicture(Graphics3d& g, const Image& checkers, const StaticMesh& box, const StaticMesh& texturedBox)
{
    g.text({20, 40}, 30, "The quick brown fox", WHITE);
    g.text({20, 65}, 14, "jumps over the lazy dog. 0123456789", YELLOW);

    g.rect({20, 90}, 100, 60, WHITE, Color(0, 80, 160));
    g.ellipse({190, 120}, 100, 60, RED, Color(80, 0, 0));
    g.ellipse({270, 120}, 12, 12, GREEN);
    g.arc({320, 120}, 60, 60, 0.5, 4, YELLOW);
    g.polygon({{380, 150}, {410, 90}, {440, 150}, {410, 130}}, WHITE, PURPLE);
    g.polyline({{460, 150}, {480, 90}, {500, 150}, {520, 90}}, GREEN);
    for (int i = 0; i < 10; i++) {
        g.line({550, 90}, {550 + 7.0 * i, 150}, WHITE);
        g.point({650 + 10.0 * i, 120}, WHITE);
    }

    g.image({20, 180}, checkers);
    g.image({50, 180}, 60, 60, checkers);
    g.imageC({160, 210}, 0.5, 60, 60, checkers);
    g.image({210, 180}, 60, 60, checkers, 0.4);
    g.rect({300, 180}, 60, 60, TRANSPARENT, RED);
    g.rect({330, 210}, 60, 60, TRANSPARENT, Color(0, 0, 255, 128));

    g.setCameraParams({0, 6, 24}, {0, 0, 0}, {0, 1, 0}, 0.1, 200);
    g.setLightParams({20, 30, 40}, WHITE);
    mat4x4 matrix;
    mat4x4 turned;
    for (int i = 0; i < 4; i++) {
        mat4x4_translate(matrix, 6.0f * i - 9, -4, 0);
        mat4x4_rotate_Y(turned, matrix, 0.4f + 0.3f * i);
        g.drawMesh(i % 2 ? texturedBox : box, turned);
    }
    for (int i = -10; i <= 10; i += 2) {
        g.line3d({static_cast<double>(i), -6, -5}, {static_cast<double>(i), -6, 5}, GREY);
    }
}

// With "picture" on the command line, it only shows the picture
int main(int argc, char** argv)
{
    Graphics3d g("Graphics benchmark", 800, 600);

    vector<Image> images;
    for (int i = 0; i < 20; i++) {
        images.emplace_back(g, 8, 8, Color(10 * i, 255 - 10 * i, 99));
    }
    StaticMesh box(g, boxTriangles({0.8, 0.8, 0.8}, WHITE));

    Image checkers(g, 16, 16, WHITE, true);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            checkers.setPixel(x, y, (x / 4 + y / 4) % 2 ? ORANGE : BLUE);
        }
    }
    checkers.updatePixels();
    StaticMesh bigBox(g, boxTriangles({3, 3, 3}, WHITE));
    StaticMesh texturedBox(g, boxTriangles({3, 3, 3}, WHITE), checkers);

    auto resetCamera = [&] { g.setCameraParams({0, 0, 60}, {0, 0, 0}, {0, 1, 0}, 0.1, 2000); };
    resetCamera();
    const Vec3d lightPosition{100, 100, 200}; // outside of the part with shadows
    g.setLightParams(lightPosition, WHITE);

    // Spread over the window
    auto place = [](int i) { return Vec2d(i * 37 % 780, i * 53 % 580); };

    auto drawBoxes = [&](double z) {
        for (int i = 0; i < 5000; i++) {
            mat4x4 matrix;
            mat4x4_translate(matrix, static_cast<float>(i % 100 - 50), static_cast<float>(i / 100 - 25), static_cast<float>(z));
            g.drawMesh(box, matrix);
        }
    };

    StaticMesh smallBox(g, boxTriangles({0.4, 0.4, 0.4}, YELLOW));
    auto drawManyBoxes = [&](const StaticMesh& even, const StaticMesh& odd) {
        for (int i = 0; i < 20000; i++) {
            mat4x4 matrix;
            mat4x4_translate(matrix, static_cast<float>(i % 100 - 50), static_cast<float>(i / 100 % 50 - 25), -10.0f * (i / 5000));
            g.drawMesh(i % 2 ? odd : even, matrix);
        }
    };

    ModelCopies boxCopies(Model::box(g, {0.8, 0.8, 0.8}));
    for (int i = 0; i < 20000; i++) {
        boxCopies.add({i % 100 - 50.0, i / 100 % 50 - 25.0, -10.0 * (i / 5000)});
    }

    // The camera is in the middle of them, so most are out of view. Each has 4,096 triangles.
    StaticMesh ball(g, sphereTriangles(2, GREEN));
    auto drawBalls = [&] {
        for (int i = 0; i < 1000; i++) {
            double angle = i * 0.1;
            double distance = 10 + i * 0.1;
            mat4x4 matrix;
            mat4x4_translate(matrix, static_cast<float>(distance * sin(angle)), static_cast<float>(i % 5 * 6 - 12), static_cast<float>(60 + distance * cos(angle)));
            g.drawMesh(ball, matrix);
        }
    };

    // The same balls, but bones move them as in an animated character
    constexpr int NumBones = 40;
    TriangularMesh<SkinnedVertex> bent;
    auto ballTriangles = sphereTriangles(2, ORANGE);
    for (size_t i = 0; i < ballTriangles.vertices.size(); i++) {
        auto bone = static_cast<uint16_t>(i * NumBones / ballTriangles.vertices.size());
        bent.vertices.push_back({ballTriangles.vertices[i], {bone, static_cast<uint16_t>((bone + 1) % NumBones), 0, 0}, {0.5, 0.5, 0, 0}});
    }
    bent.indices = ballTriangles.indices;
    StaticMesh bentBall(g, bent, checkers);
    vector<BoneMatrix> bones(NumBones);
    auto drawBentBalls = [&] {
        for (int bone = 0; bone < NumBones; bone++) {
            bones[bone] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, static_cast<float>(0.2 * sin(bone)), 0, 0, 1};
        }
        for (int i = 0; i < 1000; i++) {
            double angle = i * 0.1;
            double distance = 10 + i * 0.1;
            mat4x4 matrix;
            mat4x4_translate(matrix, static_cast<float>(distance * sin(angle)), static_cast<float>(i % 5 * 6 - 12), static_cast<float>(60 + distance * cos(angle)));
            g.drawMesh(bentBall, matrix, {.bones = bones});
        }
    };

    // With shadows in every direction, from a light in the middle of the scene
    auto drawAroundLight = [&](const function<void()>& drawScene) {
        g.setLightParams({0.5, 0.5, -5}, WHITE);
        g.setShadowDistance(150);
        drawScene();
        g.setShadowDistance(0);
        g.setLightParams(lightPosition, WHITE);
    };

    // From close to the camera to far away
    ModelCopies trees(Model::fromTriangles(g, treeTriangles(), Material{.picture = leafImage(g), .isCutOut = true}));
    for (int i = 0; i < 3000; i++) {
        const double distance = 10 + 390 * sqrt(i / 3000.0);
        trees.add({(i * 37 % 101 / 50.0 - 1) * distance, -8, 60 - distance}, Rotation::yawPitchRoll(i, 0), 1 + i % 5 * 0.1);
    }

    auto withOcclusion = [&](const function<void()>& drawScene) {
        g.setAmbientOcclusion(2);
        drawScene();
        g.setAmbientOcclusion(0);
    };

    // Lamps in front of a wall that fills the window. Each shines on a part of it.
    StaticMesh wall(g, boxTriangles({200, 200, 1}, WHITE));
    auto drawWall = [&](const MeshLook& look = {}) {
        mat4x4 matrix;
        mat4x4_identity(matrix);
        g.drawMesh(wall, matrix, look);
    };

    // The same wall with only a color picture, and with all of the pictures that a Material can have
    auto grain = [&](Color a, Color b) {
        Image image(g, 1024, 1024, a, true);
        for (int y = 0; y < 1024; y++) {
            for (int x = 0; x < 1024; x++) {
                image.setPixel(x, y, (x * y / 64) % 2 ? a : b);
            }
        }
        image.updatePixels();
        return image;
    };
    Object3d paintedWall(Model::box(g, {200, 200, 1}, grain(ORANGE, RED)));
    Object3d bumpyWall(Model::box(g, {200, 200, 1},
                                  Material{.picture = grain(ORANGE, RED),
                                           .bumps = grain(Color(128, 128, 255), Color(180, 128, 240)),
                                           .roughness = grain(WHITE, GREY),
                                           .metal = grain(BLACK, WHITE)}));

    // Hills that fill the lower half of the window, with one picture and with four
    auto   hills = [](double x, double z) { return 4 * sin(x / 20) * cos(z / 30); };
    Ground ground(grain(GREEN, Color(40, 90, 30)));
    ground.addWhere(grain(ORANGE, RED), [](double x, double z) { return 2 * sin(x / 9 + z / 13); });
    ground.addWhere(grain(WHITE, GREY), [](double x, double z) { return 2 * sin(x / 17 - z / 11); });
    ground.addOnSlopes(grain(GREY, BLACK), 0.15);
    Object3d paintedHills(Model::landscape(g, 400, 400, hills, grain(GREEN, Color(40, 90, 30)), 5), {0, -12, 0});
    Object3d blendedHills(Model::landscape(g, 400, 400, hills, ground, 5), {0, -12, 0});

    // Tiles of hills in every direction, to 1,000 away. When it moves, new ones are made all the time.
    Land land(g, [&](double x, double z) { return hills(x, z) - 12; }, ground, {.pictureSize = 5});
    do {
        land.update({0, 0, 0});
    } while (land.numLoading() > 0);
    double landPlace = 0;
    auto   drawLand = [&] {
        g.setCameraParams({landPlace, 0, 0}, {landPlace, 0, -1}, {0, 1, 0}, 0.1, 1200);
        land.update({landPlace, 0, 0});
        land.draw(g);
    };

    Image sky(g, 2048, 1024, Color(120, 170, 230), true);
    for (int y = 512; y < 1024; y++) {
        for (int x = 0; x < 2048; x++) {
            sky.setPixel(x, y, (x / 32 + y / 32) % 2 ? GREEN : GREY);
        }
    }
    sky.updatePixels();
    // The same with a sun, from a file, because only those can be brighter than white
    vector<float> skyLight;
    for (int y = 0; y < 1024; y++) {
        for (int x = 0; x < 2048; x++) {
            bool  isSun = hypot(x - 1400, y - 300) < 6;
            Color c = sky.getPixel(x, y);
            for (int part : {c.r, c.g, c.b}) {
                skyLight.push_back(isSun ? 20000.0f : pow(static_cast<float>(part) / 255, 2.2f));
            }
        }
    }
    auto skyFile = filesystem::temp_directory_path() / "graphics_benchmark_sky.hdr";
    stbi_write_hdr(skyFile.string().c_str(), 2048, 1024, 3, skyLight.data());
    Image brightSky(g, skyFile.string());
    filesystem::remove(skyFile);

    auto withSky = [&](const Image& sky, const MeshLook& look, bool hasWall) {
        g.setSky(sky);
        if (hasWall) {
            drawWall(look);
        }
    };
    auto addLamps = [&](int count) {
        const Color colors[] = {RED, GREEN, BLUE};
        for (int i = 0; i < count; i++) {
            g.addLight({i * 37 % 80 - 40.0, i * 53 % 60 - 30.0, 6}, colors[i % 3], 20);
        }
    };

    // Each has pictures of its own, and a small one that changes in every frame
    optional<Effect>      blending;
    vector<vector<Image>> effectImages;
    if (g.hasEffects()) {
        blending = Effect::fromText(g, BlendingShader);
        for (int i = 0; i < 40; i++) {
            vector<Image> own;
            for (Color color : {WHITE, GREY, ORANGE, GREEN}) {
                own.emplace_back(g, 192, 192, color);
            }
            own.emplace_back(g, 10, 10, vector<Color>(100, BLACK), true);
            effectImages.push_back(own);
        }
    }
    int  effectStep = 0;
    auto drawEffects = [&] {
        effectStep++;
        for (int i = 0; i < 40; i++) {
            Image& state = effectImages[i].back();
            for (int pixel = 0; pixel < 100; pixel++) {
                state.setPixel(pixel % 10, pixel / 10, Color((effectStep * 9 + pixel) % 256, (effectStep * 5 + pixel) % 256, 0));
            }
            state.updatePixels();
            g.effect({i % 8 * 86.0, i / 8 * 100.0}, 192, 192, *blending, effectImages[i]);
        }
    };

    auto drawGlowingBoxes = [&] {
        const Color colors[] = {RED, GREEN, BLUE, ORANGE};
        for (int i = 0; i < 20; i++) {
            mat4x4 matrix;
            mat4x4_translate(matrix, i * 37 % 60 - 30.0f, i * 53 % 40 - 20.0f, 6);
            g.drawMesh(bigBox, matrix, {.tint = colors[i % 4], .glows = true});
        }
    };

    vector<Scene> scenes{
        {"nothing", [] {}},
        {"10,000 images, 1 picture", [&] { for (int i = 0; i < 10000; i++) { g.image(place(i), images[0]); } }},
        {"10,000 images, 20 pictures mixed", [&] { for (int i = 0; i < 10000; i++) { g.image(place(i), images[i % 20]); } }},
        {"10,000 rotated images", [&] { for (int i = 0; i < 10000; i++) { g.imageC(place(i), i * 0.1, images[0]); } }},
        {"10,000 rectangles", [&] { for (int i = 0; i < 10000; i++) { g.rect(place(i), 8, 8, RED, BLUE); } }},
        {"10,000 circles", [&] { for (int i = 0; i < 10000; i++) { g.ellipse(place(i), 8, 8, RED, BLUE); } }},
        {"5,000 circles and 5,000 lines", [&] { for (int i = 0; i < 5000; i++) { g.ellipse(place(i), 8, 8, RED, BLUE); g.line(place(i), place(i) + Vec2d(8, 8), RED); } }},
        {"10,000 lines", [&] { for (int i = 0; i < 10000; i++) { g.line(place(i), place(i) + Vec2d(8, 8), RED); } }},
        {"500 texts of 20 letters", [&] { for (int i = 0; i < 500; i++) { g.text(place(i), 12, "The quick brown fox!", WHITE); } }},
        {"5,000 boxes in 3D", [&] { drawBoxes(0); }},
        {"5,000 boxes behind the camera", [&] { drawBoxes(200); }},
        {"20,000 boxes", [&] { drawManyBoxes(box, box); }},
        {"20,000 boxes, 2 kinds mixed", [&] { drawManyBoxes(box, smallBox); }},
        {"20,000 boxes with shadows", [&] { g.setShadowDistance(150); drawManyBoxes(box, box); g.setShadowDistance(0); }},
        {"20,000 boxes with one call", [&] { boxCopies.draw(g); }},
        {"the same with shadows", [&] { g.setShadowDistance(150); boxCopies.draw(g); g.setShadowDistance(0); }},
        {"20,000 boxes around a light", [&] { drawAroundLight([&] { drawManyBoxes(box, box); }); }},
        {"20,000 boxes, ambient occlusion", [&] { withOcclusion([&] { drawManyBoxes(box, box); }); }},
        {"1,000 detailed balls all around", drawBalls},
        {"1,000 balls with shadows", [&] { g.setShadowDistance(150); drawBalls(); g.setShadowDistance(0); }},
        {"1,000 balls moved by bones", drawBentBalls},
        {"3,000 trees with leaves", [&] { trees.draw(g); }},
        {"3,000 trees with shadows", [&] { g.setShadowDistance(150); trees.draw(g); g.setShadowDistance(0); }},
        {"3,000 trees with wind", [&] { g.setWind({8, 0, 3}); trees.sway = 1; trees.draw(g); trees.sway = 0; g.setWind({0, 0, 0}); }},
        {"3,000 trees with haze", [&] { g.setHaze(150, 30); trees.draw(g); g.setHaze(0); }},
        {"hills with a picture", [&] { paintedHills.draw(g); }},
        {"hills with four pictures", [&] { blendedHills.draw(g); }},
        {"endless land", [&] { drawLand(); }},
        {"endless land, flying over it", [&] { landPlace += 2.5; drawLand(); }}, // 150 m in 60 frames
        {"a wall", [&] { drawWall(); }},
        {"a wall, ambient occlusion", [&] { withOcclusion([&] { drawWall(); }); }},
        {"a wall with halos if it's bright", [&] { g.setBrightGlow(1); drawWall(); g.setBrightGlow(0); }},
        {"a wall with an exposure", [&] { g.setExposure(1.5); drawWall(); g.setExposure(0); }},
        {"a wall and 20 glowing boxes", [&] { drawWall(); drawGlowingBoxes(); }},
        {"a wall of metal", [&] { drawWall({.roughness = 0.5, .metal = 1}); }},
        {"a sky", [&] { withSky(sky, {}, false); }},
        {"a wall in the light of a sky", [&] { withSky(sky, {}, true); }},
        {"a wall of metal, reflecting a sky", [&] { withSky(sky, {.roughness = 0.1, .metal = 1}, true); }},
        {"the same with a bright .hdr sky", [&] { withSky(brightSky, {.roughness = 0.1, .metal = 1}, true); }},
        {"a wall with a picture", [&] { paintedWall.draw(g); }},
        {"a wall with a picture and maps", [&] { bumpyWall.draw(g); }},
        {"a wall with 16 more lights", [&] { addLamps(16); drawWall(); }},
        {"a wall with 64 more lights", [&] { addLamps(64); drawWall(); }},
        {"20,000 boxes, 16 more lights", [&] { addLamps(16); drawManyBoxes(box, box); }},
    };

    if (blending) {
        scenes.push_back({"40 effects with 5 pictures each", drawEffects});
    }

    string build = BUILD_NAME;
    if (build == "Debug") {
        build += OPTIMIZED_LIBRARIES ? ", with optimized libraries" : ", without optimized libraries";
    }
    vector<string> results{build, format("{:34}{:>12}{:>12}{:>12}", "", "CPU", "card", "frame")};
    for (auto& line : results) {
        cout << line << endl;
    }

    cpuMs(); // on Windows, the first call takes a while
    g.getWindow()->measureDrawing();

    size_t         scene = 0;
    int            frame = 0;
    vector<double> cpuTimes;
    vector<double> cardTimes;
    vector<double> wallTimes;
    double         lastCpu = 0;
    double         lastWall = 0;

    bool onlyPicture = argc > 1 && string(argv[1]) == "picture";

    while (g.draw()) {
        if (onlyPicture || (scene == scenes.size() && g.isKeyPressed(Key::Space))) {
            drawPicture(g, checkers, bigBox, texturedBox);
            continue;
        }
        if (scene == scenes.size()) {
            g.text({40, 594}, 14, "Hold the space bar to see a picture with one of each kind of thing", GREY);
            for (size_t i = 0; i < results.size(); i++) {
                // Text isn't all the same width, so each column has its own place
                double y = 28 + 12 * i;
                if (i == 0) {
                    g.text({40, y}, 18, results[i], YELLOW);
                    continue;
                }
                g.text({40, y}, 14, results[i].substr(0, 34), WHITE);
                g.text({480, y}, 14, results[i].substr(34, 12), WHITE, HAlign::right);
                g.text({610, y}, 14, results[i].substr(46, 12), WHITE, HAlign::right);
                g.text({740, y}, 14, results[i].substr(58), WHITE, HAlign::right);
            }
            continue;
        }

        double cpu = cpuMs();
        double wall = wallMs();
        if (frame > NumWarmUpFrames) {
            cpuTimes.push_back(cpu - lastCpu);
            cardTimes.push_back(g.getWindow()->getDrawingMs());
            wallTimes.push_back(wall - lastWall);
        }
        lastCpu = cpu;
        lastWall = wall;

        if (frame == NumWarmUpFrames + NumFrames) {
            const double card = median(cardTimes);
            results.push_back(format("{:34}{:9.2f} ms{:>12}{:9.2f} ms", scenes[scene].name, median(cpuTimes),
                                     card > 0 ? format("{:.2f} ms", card) : "?", median(wallTimes)));
            cout << results.back() << endl;
            cpuTimes.clear();
            cardTimes.clear();
            wallTimes.clear();
            frame = 0;
            scene++;
            continue;
        }
        g.clearSky();
        resetCamera();
        scenes[scene].draw();
        frame++;
    }
}
