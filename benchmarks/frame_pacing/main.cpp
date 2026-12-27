// Leave this running while other programs do what they normally do. It draws the same simple 3D
// scene in every frame, and every 10 seconds it prints how many frames came too late. When its
// window closes, it compares the late frames with the others, to show where their time went.

#include "game3d.h"
#include "graphics3d.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <exception>
#include <format>
#include <iostream>
#include <string>
#include <vector>

using namespace std;
using namespace mssm;

// Milliseconds of one frame
struct FrameInfo {
    double total{0};
    double program{0}; // the program and the engine
    double waiting{0}; // for the graphics card and the screen
    double drawing{0}; // by the graphics card, while this frame waited for it
};

double median(const vector<FrameInfo>& frames, double FrameInfo::* member)
{
    if (frames.empty()) {
        return 0;
    }
    vector<double> values;
    for (const FrameInfo& frame : frames) {
        values.push_back(frame.*member);
    }
    ranges::nth_element(values, values.begin() + values.size() / 2);
    return values[values.size() / 2];
}

string describe(const vector<FrameInfo>& frames)
{
    return format("{:9} {:9.2f} {:9.2f} {:9.2f} {:9.2f}", frames.size(), median(frames, &FrameInfo::total),
                  median(frames, &FrameInfo::program), median(frames, &FrameInfo::waiting), median(frames, &FrameInfo::drawing));
}

string timeOfDay()
{
    time_t now = time(nullptr);
    char   text[16]{};
    strftime(text, sizeof(text), "%H:%M:%S", localtime(&now));
    return text;
}

FrameInfo lastFrame(const VulkCanvasWindow& window)
{
    const FrameTimes& times = window.getFrameTimes();
    FrameInfo         frame;
    for (int part = 0; part < FrameTimes::NumParts; part++) {
        frame.total += times.ms(static_cast<FrameTimes::Part>(part));
    }
    frame.program = times.ms(FrameTimes::Program) + times.ms(FrameTimes::Engine) + times.ms(FrameTimes::Between);
    frame.waiting = times.ms(FrameTimes::GpuWait) + times.ms(FrameTimes::ScreenWait) + times.ms(FrameTimes::Present);
    frame.drawing = window.getDrawingMs();
    return frame;
}

// Returns how long one refresh takes, in milliseconds
double describeScreens()
{
    int           numScreens = 0;
    GLFWmonitor** screens = glfwGetMonitors(&numScreens);
    double        shortest = 1000.0 / 60;
    for (int i = 0; i < numScreens; i++) {
        const GLFWvidmode* mode = glfwGetVideoMode(screens[i]);
        if (mode && mode->refreshRate > 0) {
            cout << format("Screen {}: {} x {}, {} Hz\n", i + 1, mode->width, mode->height, mode->refreshRate);
            shortest = i == 0 ? 1000.0 / mode->refreshRate : shortest; // the first one is the main screen
        }
    }
    return shortest;
}

int main()
{
    try {
        Graphics3d g("Frame pacing", 1200, 800);
        auto&      window = dynamic_cast<VulkCanvasWindow&>(*g.getWindow());
        window.measureDrawing();
        g.setBackground(Color{150, 190, 225});
        g.setLightParams({20, 40, 30}, WHITE);
        g.setCameraParams({10, 9, 18}, {0, 1, 0}, {0, 1, 0}, 0.1, 1000);

        Model            post = Model::cylinder(g, 0.25, 2, Color{120, 85, 60});
        Model            ball = Model::sphere(g, 0.8, Color{90, 220, 120});
        vector<Object3d> objects;
        objects.emplace_back(Model::floor(g, 36, 36, Color{95, 135, 85}));
        for (int i = 0; i < 169; i++) {
            objects.emplace_back(i % 2 ? post : ball, Vec3d{(i % 13 - 6) * 2.5, 1, (i / 13 - 6) * 2.5});
        }

        cout << "Build: " << BUILD_NAME << "\n";
        const double refresh = describeScreens();
        const double late = 1.5 * refresh;
        cout << format("\nA frame should take {:.1f} ms. Close the window to see the summary.\n\n", refresh);
        const string columns = format("{:>9} {:>9} {:>9} {:>9} {:>9}", "frames", "ms each", "program", "waiting", "drawing");
        cout << format("{:8} {}  {:>6}\n", "", columns, "late") << flush;

        vector<FrameInfo> recent;
        vector<FrameInfo> onTimeFrames;
        vector<FrameInfo> lateFrames;
        size_t            numLate = 0;
        double            seconds = 0;
        int               numDrawn = 0;

        while (g.draw()) {
            if (!g.isDrawable()) {
                continue; // skip drawing (minimized?)
            }
            numDrawn++;
            if (numDrawn > 60) { // starting takes a while
                FrameInfo frame = lastFrame(window);
                recent.push_back(frame);
                (frame.total > late ? lateFrames : onTimeFrames).push_back(frame);
                numLate += frame.total > late;
                seconds += frame.total / 1000;
            }
            if (seconds >= 10) {
                cout << format("{} {}  {:6}\n", timeOfDay(), describe(recent), numLate) << flush;
                recent.clear();
                numLate = 0;
                seconds = 0;
            }

            for (const Object3d& object : objects) {
                object.draw(g);
            }
            g.text({20, 60}, 24, format("Late frames: {} of {}. Close the window to see where their time went.",
                                        lateFrames.size(), lateFrames.size() + onTimeFrames.size()));
            g.drawTimeStats();
        }

        cout << format("\n{:8} {}\n", "", columns);
        cout << format("{:8} {}\n", "on time", describe(onTimeFrames));
        cout << format("{:8} {}\n", "late", describe(lateFrames)) << flush;
    }
    catch (const exception& e) {
        cerr << "FATAL ERROR: " << e.what() << endl;
        return -1;
    }
    return 0;
}
