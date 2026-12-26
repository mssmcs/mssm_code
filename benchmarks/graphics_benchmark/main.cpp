// Draws a lot of each kind of thing, and shows how long a frame takes. See ../README.md.

#include "graphics3d.h"
#include "modelshapes.h"
#include "staticmesh.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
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

struct Scene {
    string           name;
    function<void()> draw;
};

int main()
{
    Graphics3d g("Graphics benchmark", 800, 600);

    vector<Image> images;
    for (int i = 0; i < 20; i++) {
        images.emplace_back(g, 8, 8, Color(10 * i, 255 - 10 * i, 99));
    }
    StaticMesh box(g, boxTriangles({0.8, 0.8, 0.8}, WHITE));

    g.setCameraParams({0, 0, 60}, {0, 0, 0}, {0, 1, 0}, 0.1, 2000);
    g.setLightParams({50, 50, 100}, WHITE);

    // Spread over the window
    auto place = [](int i) { return Vec2d(i * 37 % 780, i * 53 % 580); };

    auto drawBoxes = [&](double z) {
        for (int i = 0; i < 5000; i++) {
            mat4x4 matrix;
            mat4x4_translate(matrix, static_cast<float>(i % 100 - 50), static_cast<float>(i / 100 - 25), static_cast<float>(z));
            g.drawMesh(box, matrix);
        }
    };

    vector<Scene> scenes{
        {"nothing", [] {}},
        {"10,000 images, 1 picture", [&] { for (int i = 0; i < 10000; i++) { g.image(place(i), images[0]); } }},
        {"10,000 images, 20 pictures mixed", [&] { for (int i = 0; i < 10000; i++) { g.image(place(i), images[i % 20]); } }},
        {"10,000 rotated images", [&] { for (int i = 0; i < 10000; i++) { g.imageC(place(i), i * 0.1, images[0]); } }},
        {"10,000 rectangles", [&] { for (int i = 0; i < 10000; i++) { g.rect(place(i), 8, 8, RED, BLUE); } }},
        {"10,000 circles", [&] { for (int i = 0; i < 10000; i++) { g.ellipse(place(i), 8, 8, RED, BLUE); } }},
        {"10,000 lines", [&] { for (int i = 0; i < 10000; i++) { g.line(place(i), place(i) + Vec2d(8, 8), RED); } }},
        {"500 texts of 20 letters", [&] { for (int i = 0; i < 500; i++) { g.text(place(i), 12, "The quick brown fox!", WHITE); } }},
        {"5,000 boxes in 3D", [&] { drawBoxes(0); }},
        {"5,000 boxes behind the camera", [&] { drawBoxes(200); }},
    };

    string build = BUILD_NAME;
    if (build == "Debug") {
        build += OPTIMIZED_LIBRARIES ? ", with optimized libraries" : ", without optimized libraries";
    }
    vector<string> results{build, format("{:34}{:>12}{:>12}", "", "CPU", "frame")};
    for (auto& line : results) {
        cout << line << endl;
    }

    cpuMs(); // on Windows, the first call takes a while

    size_t         scene = 0;
    int            frame = 0;
    vector<double> cpuTimes;
    vector<double> wallTimes;
    double         lastCpu = 0;
    double         lastWall = 0;

    while (g.draw()) {
        if (scene == scenes.size()) {
            for (size_t i = 0; i < results.size(); i++) {
                // Text isn't all the same width, so each column has its own place
                double y = 60 + 30.0 * i;
                if (i == 0) {
                    g.text({40, y}, 20, results[i], YELLOW);
                    continue;
                }
                g.text({40, y}, 20, results[i].substr(0, 34), WHITE);
                g.text({500, y}, 20, results[i].substr(34, 12), WHITE, HAlign::right);
                g.text({640, y}, 20, results[i].substr(46), WHITE, HAlign::right);
            }
            continue;
        }

        double cpu = cpuMs();
        double wall = wallMs();
        if (frame > NumWarmUpFrames) {
            cpuTimes.push_back(cpu - lastCpu);
            wallTimes.push_back(wall - lastWall);
        }
        lastCpu = cpu;
        lastWall = wall;

        if (frame == NumWarmUpFrames + NumFrames) {
            results.push_back(format("{:34}{:9.2f} ms{:9.2f} ms", scenes[scene].name, median(cpuTimes), median(wallTimes)));
            cout << results.back() << endl;
            cpuTimes.clear();
            wallTimes.clear();
            frame = 0;
            scene++;
            continue;
        }
        scenes[scene].draw();
        frame++;
    }
}
