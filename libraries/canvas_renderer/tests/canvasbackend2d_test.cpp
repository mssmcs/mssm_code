#include <algorithm>
#include <cmath>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <vector>

#include "canvasbackendtest.h"
#include "canvasimageloader.h"

using namespace mssm;

TEST_F(CanvasBackendTest, DrawsShapesInTheRightPlaceAndColor)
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

TEST_F(CanvasBackendTest, FillsTheBackground)
{
    canvas->setBackground(Color(10, 20, 30));
    finish();
    EXPECT_EQ(at(0, 0), Color(10, 20, 30));
    EXPECT_EQ(at(99, 59), Color(10, 20, 30));
}

TEST_F(CanvasBackendTest, SmoothsSlantedEdges)
{
    canvas->polygon({{10, 10}, {50, 10}, {10, 50}}, TRANSPARENT, WHITE);
    finish();
    EXPECT_EQ(at(15, 15), WHITE);
    EXPECT_GT(at(30, 29).r, 30);
    EXPECT_LT(at(30, 29).r, 225);
}

TEST_F(CanvasBackendTest, SmoothEdgesCanBeTurnedOffAndOn)
{
    for (bool smooth : {false, true, false}) {
        canvas->setSmoothEdges(smooth);
        for (int i = 0; i < 3; i++) {
            canvas->beginFrame(100, 60);
            canvas->polygon({{10, 10}, {50, 10}, {10, 50}}, TRANSPARENT, WHITE);
            canvas->rect({60, 5}, 20, 10, TRANSPARENT, RED);
            canvas->ellipse({75, 40}, 20, 20, TRANSPARENT, GREEN);
            finish();
        }
        EXPECT_EQ(at(15, 15), WHITE);
        EXPECT_EQ(at(5, 5), BLACK);
        EXPECT_EQ(std::count(pixels.begin(), pixels.end(), RED), 200);
        auto isGray = [](auto& c) { return c.r == c.b && c.r > 5 && c.r < 250; };
        auto isDarkGreen = [](auto& c) { return c.r == 0 && c.g > 20 && c.g < 235; };
        EXPECT_EQ(std::ranges::any_of(pixels, isGray), smooth);
        EXPECT_GT(std::ranges::count_if(pixels, isDarkGreen), 15); // an ellipse is always smooth
    }
}

// How much of the picture has this color, where 1 is a whole pixel
static double coverage(const std::vector<Color>& pixels, uint8_t Color::*channel)
{
    double sum = 0;
    for (auto& c : pixels) {
        sum += (c.*channel) / 255.0;
    }
    return sum;
}

TEST_F(CanvasBackendTest, EllipsesHaveTheRightSizeWithSmoothEdges)
{
    constexpr double pi = std::numbers::pi;
    canvas->ellipse({30, 30}, 40, 20, TRANSPARENT, RED);
    canvas->ellipse({75, 30}, 20, 20, GREEN);
    finish();
    EXPECT_NEAR(coverage(pixels, &Color::r), pi * 20 * 10, 3);
    EXPECT_NEAR(coverage(pixels, &Color::g), 2 * pi * 10, 1.5); // the border is 1 pixel wide
    EXPECT_EQ(at(30, 30), RED);
    EXPECT_EQ(at(11, 30), RED);
    EXPECT_EQ(at(30, 21), RED);
    EXPECT_EQ(at(8, 30), BLACK);
    EXPECT_EQ(at(12, 22), BLACK);
    EXPECT_EQ(at(75, 30), BLACK);
    EXPECT_NEAR(at(64, 30).g, 128, 4); // half of the border is on each side of the edge
    EXPECT_NEAR(at(65, 30).g, 128, 4);
    int numSmooth = static_cast<int>(std::count_if(pixels.begin(), pixels.end(), [](auto& c) { return c.r > 20 && c.r < 235; }));
    EXPECT_GT(numSmooth, 30);
}

TEST_F(CanvasBackendTest, EllipseCenteredOnAPixelIsFilled)
{
    canvas->ellipse({20.5, 20.5}, 11, 7, TRANSPARENT, RED);
    canvas->ellipse({50.5, 20.5}, 9, 9, RED);
    finish();
    EXPECT_EQ(at(20, 20), RED);
    EXPECT_EQ(at(50, 20), BLACK);
}

TEST_F(CanvasBackendTest, EllipseBlendsItsBorderOverItsFill)
{
    canvas->rect({0, 0}, 100, 60, TRANSPARENT, BLUE);
    canvas->ellipse({30.5, 30.5}, 20, 20, Color(255, 0, 0, 128), Color(0, 255, 0, 128));
    finish();
    EXPECT_NEAR(at(30, 30).g, 128, 1);
    EXPECT_NEAR(at(30, 30).b, 127, 1);
    // The edge is in the middle of this pixel, so all of it is border, and half of it is fill
    EXPECT_NEAR(at(40, 30).r, 128, 2);
    EXPECT_NEAR(at(40, 30).g, 32, 2);
    EXPECT_NEAR(at(40, 30).b, 95, 2);
    EXPECT_EQ(at(50, 30), BLUE);
}

TEST_F(CanvasBackendTest, KeepsEllipsesInOrderAndClipsThem)
{
    canvas->ellipse({20, 20}, 30, 30, TRANSPARENT, RED);
    canvas->rect({10, 15}, 20, 10, TRANSPARENT, GREEN);
    canvas->ellipse({20, 20}, 6, 6, TRANSPARENT, BLUE);
    canvas->pushClip(60, 0, 10, 60, false);
    canvas->ellipse({60, 20}, 30, 30, TRANSPARENT, WHITE);
    canvas->popClip();
    canvas->text({80, 40}, 30, "I", RED);
    finish();
    EXPECT_EQ(at(20, 10), RED);
    EXPECT_EQ(at(12, 20), GREEN);
    EXPECT_EQ(at(20, 20), BLUE);
    EXPECT_EQ(at(58, 20), BLACK);
    EXPECT_EQ(at(62, 20), WHITE);
    EXPECT_EQ(at(71, 20), BLACK);
    EXPECT_GT(std::count(pixels.begin() + 25 * 100, pixels.end(), RED), 10);
}

TEST_F(CanvasBackendTest, EllipsesScaleUpForHighResolutionScreens)
{
    canvas->ellipse({30, 30}, 20, 20, RED);
    finish(2);
    // The radius and the border are twice as many pixels
    EXPECT_NEAR(coverage(pixels, &Color::r), 2 * std::numbers::pi * 20 * 2, 4);
    EXPECT_GT(at(39, 60).r, 235);
    EXPECT_GT(at(40, 60).r, 235);
    EXPECT_LT(at(37, 60).r, 20);
    EXPECT_LT(at(42, 60).r, 20);
}

TEST_F(CanvasBackendTest, DrawsMoreEllipsesInLaterFrames)
{
    for (int count : {3, 4000, 2}) {
        canvas->beginFrame(100, 60);
        for (int i = 0; i < count; i++) {
            canvas->ellipse({5 + i % 3 * 30, 10}, 8, 8, TRANSPARENT, WHITE);
        }
        canvas->ellipse({50, 40}, 30, 10, TRANSPARENT, Color(0, count % 256, 200));
        finish();
        EXPECT_EQ(at(50, 40), Color(0, count % 256, 200));
        EXPECT_EQ(at(38, 40), Color(0, count % 256, 200));
        EXPECT_EQ(at(50, 47), BLACK);
        for (int i = 0; i < 3; i++) {
            EXPECT_EQ(at(5 + i * 30, 10), i < count ? WHITE : BLACK);
        }
    }
}

TEST_F(CanvasBackendTest, BlendsAndClips)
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

TEST_F(CanvasBackendTest, DrawsTextInItsColor)
{
    canvas->text({5, 40}, 40, "Hill", RED);
    finish();
    EXPECT_GT(std::count(pixels.begin(), pixels.end(), RED), 100);
    for (auto& c : pixels) {
        ASSERT_EQ(c.g, 0);
        ASSERT_EQ(c.b, 0);
    }
}

TEST_F(CanvasBackendTest, ScalesUpForHighResolutionScreens)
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

TEST_F(CanvasBackendTest, DrawsManyFramesOfDifferentSizes)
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

TEST_F(CanvasBackendTest, UpdatesPartOfATexture)
{
    const Color colors[] = {RED, GREEN, BLUE, WHITE};
    auto texture = backend().createTexture(4, 2, TextureFormat::RGBA, TextureFilter::Sharp);
    backend().updateTexture(texture, {0, 0, 4, 1}, colors, 16);
    // From a picture 2 pixels wide, copy its left column over the right column
    backend().updateTexture(texture, {3, 0, 1, 2}, colors, 8);

    CanvasFrame frame;
    frame.width = 100;
    frame.height = 60;
    // Two triangles that cover the top left 4 x 2 pixels
    const uint32_t kind = makeKind(CanvasKind::Picture, 0);
    frame.vertices = {{0, 0, 0, 0, WHITE, kind}, {4, 0, 1, 0, WHITE, kind}, {4, 2, 1, 1, WHITE, kind},
                      {0, 0, 0, 0, WHITE, kind}, {4, 2, 1, 1, WHITE, kind}, {0, 2, 0, 1, WHITE, kind}};
    frame.draws = {{{texture}, {0, 0, 100, 60}, 0, 6}};
    pixels = screen->draw(100, 60, [&] { backend().draw(frame); });

    EXPECT_EQ(at(0, 0), RED);
    EXPECT_EQ(at(1, 0), GREEN);
    EXPECT_EQ(at(2, 0), BLUE);
    EXPECT_EQ(at(3, 0), RED);
    EXPECT_EQ(at(3, 1), BLUE);

    // A draw can still have a texture that is gone, if nothing uses it
    backend().destroyTexture(texture);
    for (auto& vertex : frame.vertices) {
        vertex.kind = makeKind(CanvasKind::Plain, 0);
    }
    for (int i = 0; i < 6; i++) {
        pixels = screen->draw(100, 60, [&] { backend().draw(frame); });
        EXPECT_EQ(numDrawn(), 8);
    }
}

TEST_F(CanvasBackendTest, DrawsImagesSharpOrSmooth)
{
    // The same 2 x 1 image, half red and half blue, as made by an app and as loaded from a file
    CanvasImageLoader loader(backend());
    Image sharp(loader, 2, 1, RED, true);
    sharp.setPixel(1, 0, BLUE);
    sharp.updatePixels();
    std::filesystem::path file = assets / "image.png";
    sharp.save(file.string());
    Image smooth(loader, file.string());
    std::filesystem::remove(file);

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

TEST_F(CanvasBackendTest, DrawsAllKindsOfShapesInOrder)
{
    CanvasImageLoader loader(backend());
    Image image(loader, 4, 4, GREEN);
    for (int i = 0; i < 3; i++) {
        canvas->rect({0, 0}, 40, 40, TRANSPARENT, BLUE);
        canvas->image({5, 5}, 30, 30, image);
        canvas->ellipse({20, 20}, 20, 20, TRANSPARENT, RED);
        canvas->image({18, 18}, image);
        canvas->rect({19, 19}, 1, 1, TRANSPARENT, WHITE);
        canvas->text({45, 40}, 40, "I", RED);
        canvas->rect({45, 30}, 40, 5, TRANSPARENT, BLUE);
    }
    finish();
    EXPECT_EQ(at(2, 2), BLUE);
    EXPECT_EQ(at(7, 7), GREEN);
    EXPECT_EQ(at(13, 20), RED);
    EXPECT_EQ(at(18, 18), GREEN);
    EXPECT_EQ(at(19, 19), WHITE);
    EXPECT_GT(std::count(pixels.begin() + 5 * 100, pixels.begin() + 30 * 100, RED), 200);
    for (int x = 45; x < 85; x++) {
        ASSERT_EQ(at(x, 32), BLUE);
    }
}

TEST_F(CanvasBackendTest, DrawsMoreImagesThanFitInOneDraw)
{
    CanvasImageLoader loader(backend());
    std::vector<Image> images;
    auto colorOf = [](int i) { return Color(5 * i + 20, 255 - 5 * i, 100); };
    for (int i = 0; i < 40; i++) {
        images.emplace_back(loader, 2, 2, colorOf(i));
    }
    // In different orders, so an image isn't always in the same place
    for (int step : {1, 1, 7, 11, 1}) {
        canvas->beginFrame(100, 60);
        for (int n = 0; n < 80; n++) {
            int i = n * step % 40;
            canvas->image({i * 2, n < 40 ? 0 : 10}, images[i]);
        }
        finish();
        for (int i = 0; i < 40; i++) {
            ASSERT_EQ(at(i * 2, 0), colorOf(i)) << i << " with step " << step;
            ASSERT_EQ(at(i * 2 + 1, 11), colorOf(i)) << i << " with step " << step;
        }
    }
}

TEST_F(CanvasBackendTest, ImagesCanGoAwayBetweenFrames)
{
    CanvasImageLoader loader(backend());
    auto kept = std::make_unique<Image>(loader, 2, 2, GREEN);
    for (int frame = 0; frame < 30; frame++) {
        Image shortLived(loader, 2, 2, Color(200, 8 * frame, 0));
        canvas->beginFrame(100, 60);
        canvas->image({0, 0}, shortLived);
        canvas->image({10, 0}, *kept);
        if (frame % 3 == 0) {
            shortLived = Image(loader, 2, 2, BLUE); // the first one is still drawn
            canvas->image({20, 0}, shortLived);
        }
        finish();
        ASSERT_EQ(at(0, 0), Color(200, 8 * frame, 0));
        ASSERT_EQ(at(10, 0), GREEN);
        ASSERT_EQ(at(20, 0), frame % 3 == 0 ? BLUE : BLACK);
    }
    kept.reset();
    canvas->beginFrame(100, 60);
    canvas->rect({0, 0}, 10, 10, TRANSPARENT, RED); // its draw starts with the textures of the last one
    finish();
    EXPECT_EQ(numDrawn(), 100);
}

TEST_F(CanvasBackendTest, RefusesHugeImages)
{
    CanvasImageLoader loader(backend());
    EXPECT_THROW(Image(loader, 1000000, 1, RED), std::runtime_error);
}
