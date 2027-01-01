// Runs programs with a real window, and checks what is on the screen. Each graphics back end
// builds this with its own graphics.h.

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "graphics.h"
#ifdef TEST_VULKAN
#include "graphics3d.h"
#include "vulkcanvaswindow.h"
#endif

#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <X11/Xutil.h>
#undef None
#undef KeyPress

using namespace mssm;
namespace fs = std::filesystem;

namespace {

int numWindows()
{
    Display* display = XOpenDisplay(nullptr);
    Window   root{};
    Window   parent{};
    Window*  children{nullptr};
    unsigned count{0};
    XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children, &count);
    int numVisible = 0;
    for (unsigned i = 0; i < count; i++) {
        XWindowAttributes attributes{};
        if (XGetWindowAttributes(display, children[i], &attributes) && attributes.map_state == IsViewable) {
            numVisible++;
        }
    }
    XFree(children);
    XCloseDisplay(display);
    return numVisible;
}

// getWindow is only for derived classes
struct WindowAccess : CoreWindowGLFW {
    using CoreWindowGLFW::getWindow;
    using CoreWindowGLFW::postEvent;
};

template <typename G>
Color pixelAt(G& g, int x, int y)
{
    auto&   window = dynamic_cast<CoreWindowGLFW&>(*g.getWindow());
    auto*   glfwWindow = (window.*&WindowAccess::getWindow)();
    XImage* picture = XGetImage(glfwGetX11Display(), glfwGetX11Window(glfwWindow), x, y, 1, 1, AllPlanes, ZPixmap);
    if (!picture) {
        return TRANSPARENT;
    }
    unsigned long pixel = XGetPixel(picture, 0, 0);
    XDestroyImage(picture);
    auto channel = [&](int shift) { return static_cast<int>(pixel >> shift & 0xFF); };
    return Color(channel(16), channel(8), channel(0));
}

// The frame can take a moment to reach the screen
template <typename G>
bool shows(G& g, int x, int y, Color expected)
{
    for (int i = 0; i < 100; i++) {
        if (pixelAt(g, x, y) == expected) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

void fill(Image& image, Color c)
{
    for (int y = 0; y < image.height(); y++) {
        for (int x = 0; x < image.width(); x++) {
            image.setPixel(x, y, c);
        }
    }
    image.updatePixels();
}

void drawFrames(Graphics& g, const Image& image, int count = 3)
{
    for (int i = 0; i < count; i++) {
        g.draw();
        g.image({0, 0}, image);
    }
    g.draw(); // shows the last one
}

} // namespace

class GraphicsWindowTest : public ::testing::Test
{
protected:
    std::string file = (fs::temp_directory_path() / "mssm_graphics_window_test.png").string();

    void SetUp() override
    {
#ifdef TEST_VULKAN
        // Also throw an error if two frames use the same memory at once. The name depends on the
        // version of the validation layers.
        setenv("VK_LAYER_VALIDATE_SYNC", "1", 1);
        setenv("VK_VALIDATION_VALIDATE_SYNC", "1", 1);
#endif
        if (!glfwInit() || glfwGetPlatform() != GLFW_PLATFORM_X11) {
            GTEST_SKIP() << "no X11 screen";
        }
    }
    void TearDown() override { fs::remove(file); }

    void saveRedFile(Graphics& g) { Image(g, 40, 40, RED, true).save(file); }
};

TEST_F(GraphicsWindowTest, ChangedPixelsShowAfterUpdatePixels)
{
    Graphics g("test", 200, 200);
    Image    image(g, 40, 40, RED, true);
    drawFrames(g, image);
    EXPECT_TRUE(shows(g, 20, 20, RED));

    fill(image, GREEN);
    drawFrames(g, image);
    EXPECT_TRUE(shows(g, 20, 20, GREEN));
}

TEST_F(GraphicsWindowTest, PixelsAreReadyRightAwayAndStayInPlace)
{
    Graphics g("test", 200, 200);
    saveRedFile(g);
    Image fromFile(g, file, true);
    Image fromColor(g, 40, 40, BLUE, true);
    auto* filePixels = fromFile.pixels();
    auto* colorPixels = fromColor.pixels();
    ASSERT_NE(filePixels, nullptr);
    EXPECT_EQ(fromFile.getPixel(5, 5), RED);
    EXPECT_EQ(fromColor.getPixel(5, 5), BLUE);

    drawFrames(g, fromFile);
    EXPECT_EQ(fromFile.pixels(), filePixels);
    EXPECT_EQ(fromColor.pixels(), colorPixels);
}

TEST_F(GraphicsWindowTest, ChangingAnImageDoesNotChangeOthersFromTheSameFile)
{
    Graphics g("test", 200, 200);
    saveRedFile(g);
    Image plain(g, file);
    Image changed(g, file, true);
    Image other(g, file, true);
    ASSERT_NE(changed.pixels(), nullptr);
    fill(changed, GREEN);
    EXPECT_EQ(other.getPixel(5, 5), RED);
    EXPECT_EQ(Image(g, file, true).getPixel(5, 5), RED);

    drawFrames(g, plain);
    EXPECT_TRUE(shows(g, 20, 20, RED));
    drawFrames(g, Image(g, file));
    EXPECT_TRUE(shows(g, 20, 20, RED));
    drawFrames(g, changed);
    EXPECT_TRUE(shows(g, 20, 20, GREEN));
}

TEST_F(GraphicsWindowTest, ShowsImagesThatAreMadeDuringTheFrame)
{
    Graphics g("test", 200, 200);
    Image    old(g, 40, 40, BLUE);
    // More images than fit in Vulkan's 60 places, so that new ones replace old ones
    for (int i = 0; i < 80; i++) {
        g.draw();
        g.image({0, 0}, old);
        g.image({50, 0}, Image(g, 40, 40, i % 2 ? GREEN : RED));
        g.rect({100, 0}, 40, 40, WHITE, WHITE);
        g.image({0, 50}, Image(g, 40, 40, i % 2 ? RED : GREEN));
        g.image({50, 50}, old);
    }
    g.draw();
    EXPECT_TRUE(shows(g, 70, 20, GREEN));
    EXPECT_TRUE(shows(g, 20, 70, RED));
    EXPECT_TRUE(shows(g, 20, 20, BLUE));
    EXPECT_TRUE(shows(g, 70, 70, BLUE));
    EXPECT_TRUE(shows(g, 120, 20, WHITE));
}

TEST_F(GraphicsWindowTest, KeepsDrawingWhileAnImageLoads)
{
    Graphics g("test", 200, 200);
    Image(g, 1200, 1100, GREEN, true).save(file); // it's sent in two pieces
    auto loading = Image::startLoading(g, file);
    int  numFrames = 0;
    while (g.numLoading() > 0) {
        ASSERT_TRUE(g.draw());
        g.rect({100, 0}, 40, 40, WHITE, WHITE);
        ASSERT_LT(numFrames++, 100000);
    }
    ASSERT_TRUE(loading.isReady());
    Image image = loading.get();
    EXPECT_EQ(image.width(), 1200);
    for (int i = 0; i < 3; i++) {
        g.draw();
        g.image({0, 0}, 80, 80, image);
    }
    g.draw();
    EXPECT_TRUE(shows(g, 5, 5, GREEN));
    EXPECT_TRUE(shows(g, 75, 75, GREEN));
}

TEST_F(GraphicsWindowTest, ClosesWhileImagesLoad)
{
    Loading<Image> loading;
    {
        Graphics g("test", 200, 200);
        Image(g, 1200, 1100, GREEN, true).save(file);
        for (int i = 0; i < 20; i++) {
            loading = Image::startLoading(g, file);
        }
        g.draw();
        g.draw();
    }
    EXPECT_TRUE(loading.isReady());
}

TEST_F(GraphicsWindowTest, TakesOwnershipOfPixels)
{
    Graphics g("test", 200, 200);
    for (bool cachePixels : {true, false}) {
        Image image(g);
        image.img = g.initImg(2, 1, new Color[2]{RED, GREEN}, cachePixels);
        if (cachePixels) {
            EXPECT_EQ(image.getPixel(1, 0), GREEN);
        }
        drawFrames(g, image);
    }
}

TEST_F(GraphicsWindowTest, SavingWithoutCachedPixelsSaysWhatWentWrong)
{
    Graphics g("test", 200, 200);
    saveRedFile(g);
    Image image(g, file);
    EXPECT_THROW(image.save(file), std::runtime_error);
    EXPECT_THROW(Image(g).save(file), std::runtime_error);
}

TEST_F(GraphicsWindowTest, PolygonShowsAfterManyOtherShapes)
{
    // Vulkan starts with room for 1000 corners, and gets more when it runs out
    Graphics g("test", 200, 200);
    g.draw();
    g.points(std::vector<Vec2d>(990, Vec2d{5, 5}), RED);
    std::vector<Vec2d> corners;
    for (int i = 0; i < 40; i++) {
        corners.push_back({100 + 50 * std::cos(i * M_PI / 20), 100 + 50 * std::sin(i * M_PI / 20)});
    }
    g.polygon(corners, TRANSPARENT, GREEN);
    g.draw();
    EXPECT_TRUE(shows(g, 100, 100, GREEN));
}

TEST_F(GraphicsWindowTest, WindowClosesAndImagesCanOutliveIt)
{
    int before = numWindows();
    std::optional<Image> image;
    {
        Graphics g("test", 200, 200);
        g.getWindow()->setCursor(CoreWindowCursor::hand);
        image.emplace(g, 40, 40, RED, true);
        drawFrames(g, *image);
        EXPECT_EQ(numWindows(), before + 1);
    }
    EXPECT_EQ(numWindows(), before);
    image->updatePixels(); // does nothing
    image.reset();

    Graphics g("the next window", 200, 200);
    Image    next(g, 40, 40, GREEN);
    drawFrames(g, next);
    EXPECT_TRUE(shows(g, 20, 20, GREEN));
}

TEST_F(GraphicsWindowTest, DrawsEverywhereAfterResizing)
{
    Graphics g("test", 200, 200);
    auto& window = dynamic_cast<CoreWindowGLFW&>(*g.getWindow());
    for (int size : {300, 150, 250}) {
        glfwSetWindowSize((window.*&WindowAccess::getWindow)(), size, size);
        for (int i = 0; i < 1000 && (g.width() != size || i < 3); i++) {
            ASSERT_TRUE(g.draw());
            g.rect({0, 0}, g.width(), g.height(), GREEN, GREEN);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        EXPECT_TRUE(shows(g, size - 5, size - 5, GREEN));
    }
}

TEST_F(GraphicsWindowTest, KeepsDrawingWhenVsyncChanges)
{
    Graphics g("test", 200, 200);
    Image    red(g, 40, 40, RED);
    Image    green(g, 40, 40, GREEN);
    for (bool vsync : {false, true, false}) {
        g.settings().vsync = vsync;
        drawFrames(g, vsync ? red : green);
        EXPECT_TRUE(shows(g, 20, 20, vsync ? RED : GREEN));
    }
}

TEST_F(GraphicsWindowTest, DisplayScaleIsForTheWindowsOwnUnits)
{
    Graphics g("test", 200, 200);
    auto*    window = (dynamic_cast<CoreWindowGLFW&>(*g.getWindow()).*&WindowAccess::getWindow)();
    float    monitorScale{};
    int      widthInPixels{};
    glfwGetWindowContentScale(window, &monitorScale, nullptr);
    glfwGetFramebufferSize(window, &widthInPixels, nullptr);
    EXPECT_NEAR(g.displayScale() * widthInPixels, monitorScale * g.width(), 0.01);
}

TEST_F(GraphicsWindowTest, FullScreenComesAndGoes)
{
    Graphics g("test", 200, 150);
    auto*    window = (dynamic_cast<CoreWindowGLFW&>(*g.getWindow()).*&WindowAccess::getWindow)();
    glfwSetWindowPos(window, 70, 30);
    const GLFWvidmode* screen = glfwGetVideoMode(glfwGetPrimaryMonitor());

    auto drawUntilWidthIs = [&](int width) {
        for (int i = 0; i < 1000 && (g.width() != width || i < 3); i++) {
            ASSERT_TRUE(g.draw());
            g.rect({0, 0}, g.width(), g.height(), GREEN, GREEN);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        EXPECT_EQ(g.width(), width);
        EXPECT_TRUE(shows(g, width - 5, g.height() - 5, GREEN));
    };
    drawUntilWidthIs(200);
    g.settings().fullScreen = true;
    drawUntilWidthIs(screen->width);
    EXPECT_NE(glfwGetWindowMonitor(window), nullptr);

    g.settings().fullScreen = false;
    drawUntilWidthIs(200);
    EXPECT_EQ(glfwGetWindowMonitor(window), nullptr);
    EXPECT_EQ(g.height(), 150);
    int x{};
    int y{};
    glfwGetWindowPos(window, &x, &y);
    EXPECT_EQ(x, 70);
    EXPECT_EQ(y, 30);
}

TEST_F(GraphicsWindowTest, MutedInputStaysWithTheWindow)
{
    Graphics g("test", 200, 200);
    auto&    window = dynamic_cast<CoreWindowGLFW&>(*g.getWindow());
    auto     press = [&] { (window.*&WindowAccess::postEvent)(0, 0, EvtType::KeyPress, ModKey::None, 'A'); };
    g.draw();
    press();
    EXPECT_TRUE(g.onKeyPress('A'));

    window.muteInput(true);
    g.draw();
    press();
    EXPECT_FALSE(g.onKeyPress('A'));
    EXPECT_TRUE(window.onKeyPress('A'));

    window.muteInput(false);
    g.draw();
    press();
    EXPECT_TRUE(g.onKeyPress('A'));
    EXPECT_EQ(g.events().size(), 1);
}

#ifdef TEST_TIME_STATS

TEST_F(GraphicsWindowTest, SettingShowsTimeStatsOnTopOfEverything)
{
    Graphics g("test", 200, 200);
    for (bool isShown : {true, false}) {
        g.settings().showFrameTimes = isShown;
        for (int i = 0; i < 3; i++) {
            g.draw();
            g.rect({0, 0}, 200, 200, BLUE, BLUE);
            g.setClip(0, 100, 10, 10);
        }
        g.draw();
        EXPECT_TRUE(shows(g, 100, 0, isShown ? YELLOW : BLUE));
    }
}

TEST_F(GraphicsWindowTest, KeepsDrawingWhenSmoothEdgesChange)
{
    Graphics g("test", 200, 200);
    for (bool smooth : {false, true, false}) {
        g.settings().smoothEdges = smooth;
        const Color color = smooth ? RED : GREEN;
        for (int i = 0; i < 3; i++) {
            g.draw();
            g.rect({0, 0}, 200, 200, color, color);
        }
        g.draw();
        EXPECT_TRUE(shows(g, 100, 100, color));
    }
}

TEST_F(GraphicsWindowTest, TimeStatsMeasureEveryPartOfAFrame)
{
#ifdef TEST_VULKAN
    using Window = VulkCanvasWindow;
    constexpr int FirstPart = FrameTimes::GpuWait;
#else
    using Window = WebGpuWindow;
    constexpr int FirstPart = FrameTimes::ScreenWait; // it can't measure the one before
#endif
    Graphics g("test", 200, 200);
    for (int i = 0; i < 4; i++) {
        ASSERT_TRUE(g.draw());
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        g.drawTimeStats();
    }
    ASSERT_TRUE(g.draw());
    EXPECT_TRUE(shows(g, 100, 0, YELLOW)); // the box around the bar
    auto& times = dynamic_cast<Window&>(*g.getWindow()).getFrameTimes();
    for (int part = FirstPart; part < FrameTimes::NumParts; part++) {
        EXPECT_GT(times.ms(static_cast<FrameTimes::Part>(part)), 0) << "part " << part;
    }
    EXPECT_GE(times.ms(FrameTimes::Program), 20);
}

#endif

#ifdef TEST_VULKAN

TEST_F(GraphicsWindowTest, AllPointsShowWhenTheyNeedMoreRoom)
{
    Graphics g("test", 200, 200);
    g.draw();
    g.points(std::vector<Vec2d>(500, Vec2d{5, 5}), RED);
    // The first 400 are in one place, and the rest in another
    std::vector<Vec2d> points(800, Vec2d{5, 5});
    for (int i = 0; i < 400; i++) {
        points[i] = {90 + i % 20, 90 + i / 20};
    }
    g.points(points, GREEN);
    g.draw();
    EXPECT_TRUE(shows(g, 100, 100, GREEN));
}

TEST_F(GraphicsWindowTest, FramesDoNotShareTheDepthBufferAtTheSameTime)
{
    // The validation layers throw an error if they do
    Graphics3d g("test", 200, 200);
    for (int i = 0; i < 6; i++) {
        ASSERT_TRUE(g.draw());
        g.polygon3d({{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}}, TRANSPARENT, GREEN);
    }
}

namespace {

StaticMesh makeSquare(Graphics3d& g, const Image& texture)
{
    TriangularMesh<Vertex3dUV> square;
    for (Vec3f corner : {Vec3f{-1, -1, 0}, Vec3f{1, -1, 0}, Vec3f{1, 1, 0}, Vec3f{-1, 1, 0}}) {
        Vertex3dUV vertex{};
        vertex.pos = corner;
        vertex.normal = {0, 0, 1};
        vertex.uv = {0.5f, 0.5f};
        vertex.color = {1, 1, 1, 1};
        square.vertices.push_back(vertex);
    }
    square.indices = {0, 1, 2, 0, 2, 3};
    return StaticMesh(g, square, texture);
}

} // namespace

TEST_F(GraphicsWindowTest, MeshesCanBeMadeDuringTheFrameAndOutliveTheWindow)
{
    std::optional<StaticMesh> kept;
    {
        Graphics3d g("test", 200, 200);
        g.setCameraParams({0, 0, 1.5}, {0, 0, 0}, {0, 1, 0}, 0.1, 10);
        mat4x4 identity;
        mat4x4_identity(identity);
        MeshLook look;
        look.glows = true;
        for (int i = 0; i < 10; i++) {
            g.draw();
            g.drawMesh(makeSquare(g, Image(g, 4, 4, i % 2 ? GREEN : RED)), identity, look);
        }
        g.draw();
        EXPECT_TRUE(shows(g, 100, 100, GREEN));

        kept.emplace(makeSquare(g, Image(g, 4, 4, RED)));
    }
    kept.reset();
}

// The graphics card can't really be lost here, so one of its functions says that it was
TEST_F(GraphicsWindowTest, GoesOnAfterTheGraphicsCardIsLost)
{
    using Functions = VolkDeviceTable;
    struct Way {
        const char* name;
        void (*lose)(Functions& functions);
        bool setsVsync{false}; // this makes a new swap chain
    };
    const Way ways[] = {
        {"while waiting", [](Functions& f) { f.vkWaitForFences = [](auto...) { return VK_ERROR_DEVICE_LOST; }; }},
        {"getting a picture", [](Functions& f) { f.vkAcquireNextImageKHR = [](auto...) { return VK_ERROR_DEVICE_LOST; }; }},
        {"losing the surface", [](Functions& f) { f.vkAcquireNextImageKHR = [](auto...) { return VK_ERROR_SURFACE_LOST_KHR; }; }},
        {"drawing", [](Functions& f) { f.vkQueueSubmit = [](auto...) { return VK_ERROR_DEVICE_LOST; }; }},
        {"showing", [](Functions& f) { f.vkQueuePresentKHR = [](auto...) { return VK_ERROR_DEVICE_LOST; }; }},
        {"configuring", [](Functions& f) { f.vkCreateSwapchainKHR = [](auto...) { return VK_ERROR_DEVICE_LOST; }; }, true},
    };

    Graphics3d g("test", 200, 200);
    auto&      window = dynamic_cast<VulkCanvasWindow&>(*g.getWindow());
    g.setCameraParams({0, 0, 1.5}, {0, 0, 0}, {0, 1, 0}, 0.1, 10);
    mat4x4 identity;
    mat4x4_identity(identity);
    MeshLook look;
    look.glows = true;
    const Image      image(g, 40, 40, BLUE);
    const StaticMesh mesh = makeSquare(g, Image(g, 4, 4, GREEN));
    auto             drawFrame = [&](const Image& picture) {
        g.draw();
        g.drawMesh(mesh, identity, look);
        g.image({0, 0}, picture);
    };

    for (const Way& way : ways) {
        SCOPED_TRACE(way.name);
        drawFrame(image);
        drawFrame(image);
        way.lose(window.getDevice().fn);
        if (way.setsVsync) {
            g.settings().vsync = false;
        }
        testing::internal::CaptureStderr();
        std::optional<Image> made;
        for (int i = 0; i < 4; i++) {
            drawFrame(image);
            if (!made) {
                made.emplace(g, 40, 40, RED); // maybe while it's lost
            }
        }
        const std::string printed = testing::internal::GetCapturedStderr();
        EXPECT_TRUE(printed.contains("Vulkan is connected again")) << printed;
        EXPECT_FALSE(window.getDevice().isLost());

        g.draw();
        EXPECT_TRUE(shows(g, 20, 20, BLUE));
        EXPECT_TRUE(shows(g, 100, 100, GREEN));
        drawFrame(*made);
        g.draw();
        EXPECT_TRUE(shows(g, 20, 20, RED));
    }
}

#endif
