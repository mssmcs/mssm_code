#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "canvasimageloader.h"
#include "canvasrenderer.h"
#include "offscreenimage.h"
#include "paths.h"
#include "webgpu_canvas_backend.h"

using namespace mssm;
namespace fs = std::filesystem;

// Draws on a 100 x 60 black canvas. What the canvas asks for is tested in canvas_renderer,
// so these tests are about WebGPU drawing it right.
class WebGpuCanvasTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    WebGpuContext context;
    std::unique_ptr<WebGpuCanvasBackend> backend;
    std::unique_ptr<CanvasRenderer> canvas;
    std::vector<Color> pixels;
    int pixelWidth{100};

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        try {
            context.connect();
        }
        catch (const std::runtime_error& e) {
            GTEST_SKIP() << e.what();
        }
        backend = std::make_unique<WebGpuCanvasBackend>(context, OffscreenImage::Format);
        canvas = std::make_unique<CanvasRenderer>(*backend);
        canvas->beginFrame(100, 60);
    }
    void TearDown() override { fs::remove_all(assets); }

    // scale: how many pixels each canvas unit has
    void finish(int scale = 1)
    {
        pixelWidth = 100 * scale;
        OffscreenImage image(context, 100 * scale, 60 * scale);
        backend->setTarget(image.view(), image.width, image.height);
        canvas->endFrame();
        pixels = image.read();
    }

    Color at(int x, int y) const { return pixels.at(y * pixelWidth + x); }

    // With 4 samples per pixel, some versions of Mesa's software GPU (llvmpipe) let half of a
    // pixel through on the left and top of a clip rectangle. Everything else must be exact.
    bool mustClipExactly() const { return context.description().find("llvmpipe") == std::string::npos; }

    int numDrawn() const
    {
        return static_cast<int>(std::count_if(pixels.begin(), pixels.end(), [](auto& c) { return !(c == BLACK); }));
    }
};

TEST_F(WebGpuCanvasTest, DrawsShapesInTheRightPlaceAndColor)
{
    canvas->rect({10, 5}, 20, 10, TRANSPARENT, Color(200, 100, 50));
    canvas->line({50, 40}, {59, 40}, GREEN);
    finish();
    EXPECT_EQ(numDrawn(), 210);
    EXPECT_EQ(at(10, 5), Color(200, 100, 50));
    EXPECT_EQ(at(29, 14), Color(200, 100, 50));
    EXPECT_EQ(at(50, 40), GREEN);
    EXPECT_EQ(at(59, 40), GREEN);
}

TEST_F(WebGpuCanvasTest, FillsTheBackground)
{
    canvas->setBackground(Color(10, 20, 30));
    finish();
    EXPECT_EQ(at(0, 0), Color(10, 20, 30));
    EXPECT_EQ(at(99, 59), Color(10, 20, 30));
}

TEST_F(WebGpuCanvasTest, SmoothsSlantedEdges)
{
    canvas->polygon({{10, 10}, {50, 10}, {10, 50}}, TRANSPARENT, WHITE);
    finish();
    EXPECT_EQ(at(15, 15), WHITE);
    EXPECT_GT(at(30, 29).r, 30);
    EXPECT_LT(at(30, 29).r, 225);
}

TEST_F(WebGpuCanvasTest, BlendsAndClips)
{
    canvas->rect({0, 0}, 20, 20, TRANSPARENT, RED);
    canvas->pushClip(10, 0, 5, 60, false);
    canvas->rect({0, 0}, 100, 60, TRANSPARENT, Color(0, 0, 255, 128));
    canvas->popClip();
    finish();
    EXPECT_EQ(at(mustClipExactly() ? 9 : 8, 5), RED);
    EXPECT_NEAR(at(10, 5).r, 127, 1);
    EXPECT_NEAR(at(10, 5).b, 128, 1);
    EXPECT_NEAR(at(14, 50).b, 128, 1);
    EXPECT_EQ(at(15, 50), BLACK);
}

TEST_F(WebGpuCanvasTest, DrawsTextInItsColor)
{
    canvas->text({5, 40}, 40, "Hill", RED);
    finish();
    EXPECT_GT(std::count(pixels.begin(), pixels.end(), RED), 100);
    for (auto& c : pixels) {
        ASSERT_EQ(c.g, 0);
        ASSERT_EQ(c.b, 0);
    }
}

TEST_F(WebGpuCanvasTest, ScalesUpForHighResolutionScreens)
{
    canvas->pushClip(10, 10, 20, 5, false);
    canvas->rect({0, 0}, 100, 60, TRANSPARENT, RED);
    canvas->popClip();
    canvas->line({50, 40}, {59, 40}, GREEN);
    finish(2);
    EXPECT_GE(numDrawn(), 40 * 10 + 10 * 4);
    EXPECT_LE(numDrawn(), (mustClipExactly() ? 40 * 10 : 41 * 11) + 10 * 4);
    EXPECT_EQ(at(20, 20), RED);
    EXPECT_EQ(at(59, 29), RED);
    EXPECT_EQ(at(100, 81), GREEN);
}

TEST_F(WebGpuCanvasTest, DrawsManyFramesOfDifferentSizes)
{
    finish();
    EXPECT_EQ(numDrawn(), 0);
    for (int count : {10, 5000, 1}) {
        canvas->beginFrame(100, 60);
        for (int i = 0; i < count; i++) {
            canvas->rect({i % 100, i / 100}, 1, 1, TRANSPARENT, WHITE);
        }
        finish();
        EXPECT_EQ(numDrawn(), count);
    }
}

TEST_F(WebGpuCanvasTest, UpdatesPartOfATexture)
{
    const Color colors[] = {RED, GREEN, BLUE, WHITE};
    auto texture = backend->createTexture(4, 2, TextureFormat::RGBA, TextureFilter::Sharp);
    backend->updateTexture(texture, {0, 0, 4, 1}, colors, 16);
    // From a picture 2 pixels wide, copy its left column over the right column
    backend->updateTexture(texture, {3, 0, 1, 2}, colors, 8);

    CanvasFrame frame;
    frame.width = 100;
    frame.height = 60;
    // Two triangles that cover the top left 4 x 2 pixels
    frame.vertices = {{0, 0, 0, 0, WHITE}, {4, 0, 1, 0, WHITE}, {4, 2, 1, 1, WHITE},
                      {0, 0, 0, 0, WHITE}, {4, 2, 1, 1, WHITE}, {0, 2, 0, 1, WHITE}};
    frame.draws = {{texture, {0, 0, 100, 60}, 0, 6}};
    OffscreenImage image(context, 100, 60);
    backend->setTarget(image.view(), 100, 60);
    backend->draw(frame);
    pixels = image.read();

    EXPECT_EQ(at(0, 0), RED);
    EXPECT_EQ(at(1, 0), GREEN);
    EXPECT_EQ(at(2, 0), BLUE);
    EXPECT_EQ(at(3, 0), RED);
    EXPECT_EQ(at(3, 1), BLUE);
    backend->destroyTexture(texture);
}

TEST_F(WebGpuCanvasTest, DrawsImagesSharpOrSmooth)
{
    // The same 2 x 1 image, half red and half blue, as made by an app and as loaded from a file
    CanvasImageLoader loader(*backend);
    Image sharp(loader, 2, 1, RED, true);
    sharp.setPixel(1, 0, BLUE);
    sharp.updatePixels();
    fs::path file = assets / "image.png";
    sharp.save(file.string());
    Image smooth(loader, file.string());

    canvas->image({0, 0}, 20, 10, sharp);
    canvas->image({0, 20}, 20, 10, smooth);
    canvas->image({40, 0}, 20, 10, sharp, 0.5);
    finish();
    EXPECT_EQ(at(0, 0), RED);
    EXPECT_EQ(at(9, 9), RED);
    EXPECT_EQ(at(10, 0), BLUE);
    EXPECT_EQ(at(19, 9), BLUE);
    EXPECT_EQ(at(20, 0), BLACK);
    EXPECT_EQ(at(0, 25), RED);
    EXPECT_EQ(at(19, 25), BLUE);
    EXPECT_NEAR(at(9, 25).r, 140, 15);
    EXPECT_NEAR(at(9, 25).b, 115, 15);
    EXPECT_NEAR(at(40, 5).r, 128, 1);
}

TEST_F(WebGpuCanvasTest, RefusesHugeImages)
{
    CanvasImageLoader loader(*backend);
    EXPECT_THROW(Image(loader, 1000000, 1, RED), std::runtime_error);
}
