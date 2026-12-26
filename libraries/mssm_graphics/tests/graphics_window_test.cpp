// Runs programs with a real window, and checks what is on the screen. Each graphics back end
// builds this with its own graphics.h.

#include <chrono>
#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>

#include "graphics.h"
#ifdef TEST_VULKAN
#include "graphics3d.h"
#include "vulkdescriptorset.h"
#endif

#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <X11/Xutil.h>
#undef None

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

#ifdef TEST_VULKAN

// Without this, what a derived class allocates in every frame isn't freed
static_assert(std::has_virtual_destructor_v<VulkDescUpdate>);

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

#endif
