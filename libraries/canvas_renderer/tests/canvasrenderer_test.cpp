#include "canvasrenderer.h"
#include "paths.h"
#include "softwarebackend.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <numbers>

using namespace mssm;
namespace fs = std::filesystem;

namespace {

constexpr double Pi = std::numbers::pi;

class TestImage : public ImageInternal
{
    TextureId id;
public:
    TestImage(TextureId id, int width, int height) : id{id} { w = width; h = height; }
    uint32_t textureIndex() const override { return id; }
private:
    void updatePixels() override {}
};

class NoLoader : public ImageLoader
{
public:
    std::shared_ptr<ImageInternal> loadImg(std::string, bool, ImageStyle) override { return nullptr; }
    std::shared_ptr<ImageInternal> createImg(int, int, Color, bool) override { return nullptr; }
    std::shared_ptr<ImageInternal> initImg(int, int, Color*, bool) override { return nullptr; }
    void saveImg(std::shared_ptr<ImageInternal>, std::string) override {}
};

} // namespace

// Draws on a 40 x 30 black canvas
class CanvasRendererTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    std::unique_ptr<CanvasRenderer> canvas;
    NoLoader loader;

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<CanvasRenderer>(backend);
        canvas->beginFrame(40, 30);
    }
    void TearDown() override
    {
        canvas.reset();
        EXPECT_TRUE(backend.textures.empty()) << "a texture was not destroyed";
        fs::remove_all(assets);
    }

    // A 2 x 2 image:  red    green
    //                 blue   white
    Image makeImage()
    {
        const Color pixels[] = {RED, GREEN, BLUE, WHITE};
        auto id = backend.createTexture(2, 2, TextureFormat::RGBA, TextureFilter::Sharp);
        backend.updateTexture(id, {0, 0, 2, 2}, pixels, 8);
        Image image(loader);
        image.img = std::make_shared<TestImage>(id, 2, 2);
        return image;
    }
};

TEST_F(CanvasRendererTest, FilledRectCoversExactPixels)
{
    canvas->rect({5, 6}, 10, 4, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 40);
    EXPECT_EQ(backend.at(5, 6), RED);
    EXPECT_EQ(backend.at(14, 9), RED);
    EXPECT_EQ(backend.at(15, 9), BLACK);
    EXPECT_EQ(backend.at(4, 6), BLACK);
}

TEST_F(CanvasRendererTest, RectBorderIsInsideAndDoesNotOverlap)
{
    canvas->rect({5, 6}, 10, 4, Color(255, 255, 255, 128), TRANSPARENT);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 40 - 8 * 2);
    EXPECT_EQ(backend.at(5, 6), backend.at(8, 6)); // a corner is no brighter than an edge
    EXPECT_EQ(backend.at(14, 9), backend.at(8, 6));
    EXPECT_EQ(backend.at(6, 7), BLACK);
}

TEST_F(CanvasRendererTest, NegativeRectSizeGoesTheOtherWay)
{
    canvas->rect({15, 10}, -10, -4, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 40);
    EXPECT_EQ(backend.at(5, 6), RED);
}

TEST_F(CanvasRendererTest, StraightLinesAreOnePixelWideAndIncludeBothEnds)
{
    canvas->line({3, 5}, {12, 5}, WHITE);
    canvas->line({20, 4}, {20, 13}, WHITE);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 20);
    EXPECT_EQ(backend.at(3, 5), WHITE);
    EXPECT_EQ(backend.at(12, 5), WHITE);
    EXPECT_EQ(backend.at(20, 4), WHITE);
    EXPECT_EQ(backend.at(20, 13), WHITE);
}

TEST_F(CanvasRendererTest, LineWithNoLengthIsADot)
{
    canvas->line({3, 5}, {3, 5}, WHITE);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 1);
    EXPECT_EQ(backend.at(3, 5), WHITE);
}

TEST_F(CanvasRendererTest, ClosedOutlineHasNoGapsOrOverlaps)
{
    canvas->polygon({{5, 5}, {15, 5}, {15, 12}, {5, 12}}, Color(255, 255, 255, 128));
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 2 * 11 + 2 * 6);
    EXPECT_EQ(backend.at(5, 5), backend.at(10, 5));
    EXPECT_EQ(backend.at(15, 12), backend.at(10, 5));
}

TEST_F(CanvasRendererTest, SharpCornerDoesNotStickOut)
{
    canvas->polyline({{5, 10}, {20, 10}, {5, 11}}, WHITE);
    canvas->endFrame();
    EXPECT_EQ(backend.at(23, 10), BLACK);
    for (auto& v : backend.frame.vertices) {
        EXPECT_LT(v.x, 22);
    }
}

TEST_F(CanvasRendererTest, FillsPolygonWithADent)
{
    // An L shape, first one way around and then the other
    canvas->polygon({{0, 0}, {10, 0}, {10, 5}, {5, 5}, {5, 10}, {0, 10}}, TRANSPARENT, RED);
    canvas->polygon({{20, 10}, {25, 10}, {25, 5}, {30, 5}, {30, 0}, {20, 0}}, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 150);
    EXPECT_EQ(backend.at(7, 7), BLACK);
    EXPECT_EQ(backend.at(27, 7), BLACK);
}

TEST_F(CanvasRendererTest, FillsConvexPolygonsOnce)
{
    // Half transparent, so a pixel that is filled twice has a different color. The second one
    // goes the other way around, and has a point in the middle of a side.
    const Color fill(255, 0, 0, 128);
    canvas->polygon({{2, 2}, {12, 2}, {16, 8}, {12, 14}, {2, 14}}, TRANSPARENT, fill);
    canvas->polygon({{20, 2}, {20, 14}, {30, 14}, {30, 8}, {30, 2}}, TRANSPARENT, fill);
    canvas->endFrame();
    EXPECT_EQ(backend.frame.vertices.size(), 2 * 3 * 3);
    EXPECT_NEAR(backend.numDrawn(), 144 + 120, 3);
    for (int y = 3; y < 13; y++) {
        for (int x : {3, 5, 7, 9, 11, 21, 23, 25, 27, 29}) {
            EXPECT_EQ(backend.at(x, y), backend.at(3, 3)) << x << ", " << y;
        }
    }
}

TEST_F(CanvasRendererTest, FillsALargeEllipseOnce)
{
    canvas->ellipse({20, 15}, 38, 28, TRANSPARENT, Color(255, 0, 0, 128));
    canvas->endFrame();
    for (int y = 6; y < 24; y++) {
        for (int x = 10; x < 30; x++) {
            EXPECT_EQ(backend.at(x, y), backend.at(20, 15)) << x << ", " << y;
        }
    }
}

TEST_F(CanvasRendererTest, FillsAnArrowWithADent)
{
    // Only one corner turns the other way
    canvas->polygon({{5, 5}, {25, 15}, {5, 25}, {15, 15}}, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_NEAR(backend.numDrawn(), 100, 10);
    EXPECT_EQ(backend.at(8, 15), BLACK);
    EXPECT_EQ(backend.at(20, 15), RED);
}

TEST_F(CanvasRendererTest, PolygonMayRepeatItsFirstPoint)
{
    canvas->polygon({{5, 5}, {15, 5}, {15, 5}, {15, 15}, {5, 15}, {5, 5}}, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 100);
}

TEST_F(CanvasRendererTest, ShapesWithTooFewPointsDrawNothing)
{
    canvas->polygon(std::vector<Vec2d>{}, WHITE, RED);
    canvas->polyline(std::vector<Vec2d>{}, WHITE);
    canvas->points(std::vector<Vec2d>{}, WHITE);
    canvas->polygon({{5, 5}, {9, 9}}, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 0);
}

TEST_F(CanvasRendererTest, EllipseHasTheRightArea)
{
    canvas->ellipse({20, 15}, 30, 20, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_NEAR(backend.numDrawn(), Pi * 15 * 10, 10);
    EXPECT_EQ(backend.at(20, 15), RED);
    EXPECT_EQ(backend.at(6, 15), RED);
    EXPECT_EQ(backend.at(6, 6), BLACK);
}

TEST_F(CanvasRendererTest, EllipsesShareADrawInOrderWithOtherShapes)
{
    canvas->ellipse({10, 10}, 10, 6, RED, BLUE);
    canvas->ellipse({20, 10}, -8, -8, RED); // a negative size is the same as a positive one
    canvas->rect({0, 0}, 40, 5, TRANSPARENT, GREEN);
    canvas->ellipse({10, 5}, 6, 6, TRANSPARENT, WHITE);
    canvas->pushClip(0, 0, 10, 30, false);
    canvas->ellipse({10, 20}, 6, 6, TRANSPARENT, WHITE);
    canvas->ellipse({10, 20}, 6, 6, TRANSPARENT, TRANSPARENT);
    canvas->endFrame();

    auto& draws = backend.frame.draws;
    ASSERT_EQ(draws.size(), 2u); // the clip is different
    EXPECT_EQ(draws[0].vertexCount, 24u);
    EXPECT_EQ(draws[1].vertexCount, 6u);
    EXPECT_EQ(backend.frame.ellipses.size(), 4u); // one of the five can't be seen
    auto& mirrored = backend.frame.ellipses.at(1);
    EXPECT_EQ(mirrored.radiusX, 4);
    EXPECT_EQ(mirrored.radiusY, 4);
    EXPECT_EQ(backend.at(10, 3), WHITE);
    EXPECT_EQ(backend.at(10, 20), BLACK);
    EXPECT_EQ(backend.at(9, 20), WHITE);
}

TEST_F(CanvasRendererTest, TinyAndSqueezedEllipsesAreTriangles)
{
    canvas->ellipse({10.5, 10.5}, 1, 1, RED);
    canvas->ellipse({10.5, 20.5}, 20, 0, RED);
    canvas->setViewport(20, 0, 20, 30);
    canvas->ellipse({20, 15}, 20, 20, TRANSPARENT, BLUE);
    canvas->endFrame();
    EXPECT_TRUE(backend.frame.ellipses.empty());
    EXPECT_EQ(backend.at(10, 10), RED);
    EXPECT_EQ(backend.at(5, 20), RED);
    EXPECT_NEAR(std::count(backend.pixels.begin(), backend.pixels.end(), BLUE), Pi * 5 * 10, 8);
}

TEST_F(CanvasRendererTest, AnglesGoCounterclockwiseFromTheRight)
{
    // A quarter circle from 0 to 90 degrees is at the top right
    canvas->pie({20, 15}, 20, 20, 0, Pi / 2, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_NEAR(backend.numDrawn(), Pi * 100 / 4, 5);
    EXPECT_EQ(backend.at(24, 10), RED);
    EXPECT_EQ(backend.at(24, 20), BLACK);
    EXPECT_EQ(backend.at(15, 10), BLACK);
}

TEST_F(CanvasRendererTest, LargePieHasItsDent)
{
    canvas->pie({20, 15}, 20, 20, 0, Pi * 1.5, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_NEAR(backend.numDrawn(), Pi * 100 * 3 / 4, 8);
    EXPECT_EQ(backend.at(24, 20), BLACK);
}

TEST_F(CanvasRendererTest, ChordCutsStraightAcross)
{
    canvas->chord({20, 15}, 20, 20, 0, Pi, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_NEAR(backend.numDrawn(), Pi * 100 / 2, 8);
    EXPECT_EQ(backend.at(20, 16), BLACK);
}

TEST_F(CanvasRendererTest, ArcIsOnlyAnOutline)
{
    canvas->arc({20, 15}, 20, 20, 0, Pi, WHITE);
    canvas->endFrame();
    EXPECT_GT(backend.numDrawn(), 20);
    EXPECT_EQ(backend.at(20, 10), BLACK);
    EXPECT_EQ(backend.at(20, 24), BLACK);
}

TEST_F(CanvasRendererTest, PointIsASmallSquare)
{
    canvas->point({10, 10}, RED);
    canvas->points({{20, 10}, {30, 10}}, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 12);
    EXPECT_EQ(backend.at(9, 9), RED);
    EXPECT_EQ(backend.at(10, 10), RED);
}

TEST_F(CanvasRendererTest, LaterShapesGoOnTopAndBlend)
{
    canvas->rect({0, 0}, 10, 10, TRANSPARENT, RED);
    canvas->rect({5, 0}, 10, 10, TRANSPARENT, Color(0, 0, 255, 128));
    canvas->endFrame();
    EXPECT_EQ(backend.at(2, 2), RED);
    EXPECT_NEAR(backend.at(7, 2).r, 127, 1);
    EXPECT_NEAR(backend.at(7, 2).b, 128, 1);
}

TEST_F(CanvasRendererTest, NestedClipsIntersect)
{
    canvas->pushClip(5, 5, 20, 20, false);
    canvas->pushClip(0, 0, 10, 10, false);
    EXPECT_TRUE(canvas->isClipped({4, 6}));
    EXPECT_TRUE(canvas->isClipped({10, 6}));
    EXPECT_FALSE(canvas->isClipped({9, 9}));
    canvas->rect({0, 0}, 40, 30, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 25);

    canvas->beginFrame(40, 30);
    canvas->pushClip(5, 5, 20, 20, false);
    canvas->pushClip(0, 0, 10, 10, true); // replaces instead
    canvas->rect({0, 0}, 40, 30, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 100);
}

TEST_F(CanvasRendererTest, PopClipGoesBackToTheOneBefore)
{
    canvas->pushClip(0, 0, 10, 10, false);
    canvas->pushClip(0, 0, 2, 2, false);
    canvas->popClip();
    canvas->rect({0, 0}, 40, 30, TRANSPARENT, RED);
    canvas->popClip();
    canvas->popClip(); // one too many does no harm
    canvas->rect({30, 20}, 5, 5, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 125);
}

TEST_F(CanvasRendererTest, ClipStaysInsideTheCanvas)
{
    canvas->setClip(-10, -10, 1000, 1000);
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, RED);
    canvas->setClip(100, 100, 5, 5);
    canvas->rect({0, 0}, 40, 30, TRANSPARENT, RED);
    canvas->endFrame();
    ASSERT_EQ(backend.frame.draws.size(), 1u);
    EXPECT_EQ(backend.frame.draws[0].clip, (CanvasRect{0, 0, 40, 30}));
    EXPECT_EQ(backend.numDrawn(), 25);
}

TEST_F(CanvasRendererTest, ClipDoesNotLastUntilTheNextFrame)
{
    canvas->pushClip(0, 0, 1, 1, false);
    canvas->endFrame();
    canvas->beginFrame(40, 30);
    canvas->rect({0, 0}, 40, 30, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 40 * 30);
}

TEST_F(CanvasRendererTest, ViewportSqueezesTheCanvas)
{
    canvas->setViewport(20, 0, 20, 15);
    canvas->rect({0, 0}, 40, 30, TRANSPARENT, RED);
    canvas->resetViewport();
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 20 * 15 + 25);
    EXPECT_EQ(backend.at(20, 14), RED);
}

TEST_F(CanvasRendererTest, NeighboringShapesShareOneDraw)
{
    for (int i = 0; i < 100; i++) {
        canvas->rect({i % 40, i % 30}, 3, 3, WHITE, RED);
        canvas->line({0, i % 30}, {39, 0}, GREEN);
    }
    EXPECT_NO_THROW(canvas->endFrame());
    EXPECT_EQ(backend.frame.draws.size(), 1u);
    EXPECT_EQ(backend.frame.draws[0].vertexCount, backend.frame.vertices.size());
}

TEST_F(CanvasRendererTest, DrawsTextInItsColor)
{
    canvas->text({5, 20}, 20, "Hi", RED);
    canvas->rect({0, 0}, 2, 2, TRANSPARENT, BLUE);
    canvas->endFrame();
    EXPECT_EQ(backend.frame.draws.size(), 1u);
    int numRed = 0;
    for (auto& c : backend.pixels) {
        numRed += c == RED;
        EXPECT_EQ(c.g, 0);
    }
    EXPECT_GT(numRed, 20);
    EXPECT_GT(canvas->textWidth(20, "Hi"), 10);
}

TEST_F(CanvasRendererTest, DrawsImageTheRightWayUp)
{
    auto image = makeImage();
    canvas->image({10, 10}, image);
    canvas->image({20, 10}, 8, 4, image);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 4 + 32);
    EXPECT_EQ(backend.at(10, 10), RED);
    EXPECT_EQ(backend.at(11, 10), GREEN);
    EXPECT_EQ(backend.at(10, 11), BLUE);
    EXPECT_EQ(backend.at(23, 11), RED);
    EXPECT_EQ(backend.at(24, 11), GREEN);
    EXPECT_EQ(backend.at(23, 12), BLUE);
    backend.destroyTexture(image.textureIndex());
}

TEST_F(CanvasRendererTest, NegativeImageSizeMirrorsItInPlace)
{
    auto image = makeImage();
    canvas->image({10, 10}, -2, 2, image);
    canvas->endFrame();
    EXPECT_EQ(backend.at(10, 10), GREEN);
    EXPECT_EQ(backend.at(11, 10), RED);
    backend.destroyTexture(image.textureIndex());
}

TEST_F(CanvasRendererTest, DrawsPartOfAnImage)
{
    auto image = makeImage();
    canvas->image({10, 10}, image, {1, 0}, 1, 2);
    canvas->image({20, 10}, 4, 4, image, {0, 1}, 1, 1);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 2 + 16);
    EXPECT_EQ(backend.at(10, 10), GREEN);
    EXPECT_EQ(backend.at(10, 11), WHITE);
    EXPECT_EQ(backend.at(22, 12), BLUE);
    backend.destroyTexture(image.textureIndex());
}

TEST_F(CanvasRendererTest, RotatesAndFadesImages)
{
    auto image = makeImage();
    canvas->imageC({10, 10}, Pi / 2, 8, 8, image);          // a quarter turn clockwise
    canvas->imageC({30, 10}, 0, 8, 8, image, {0, 0}, 1, 1, 0.5); // half see-through
    canvas->endFrame();
    EXPECT_EQ(backend.at(7, 7), BLUE);
    EXPECT_EQ(backend.at(12, 7), RED);
    EXPECT_EQ(backend.at(12, 12), GREEN);
    EXPECT_NEAR(backend.at(30, 10).r, 128, 1);
    backend.destroyTexture(image.textureIndex());
}

TEST_F(CanvasRendererTest, KeepsImagesUntilTheFrameIsDrawn)
{
    auto image = makeImage();
    auto id = image.textureIndex();
    std::weak_ptr<ImageInternal> internal = image.img;
    canvas->image({10, 10}, image);
    image = Image(loader);
    EXPECT_FALSE(internal.expired());
    canvas->endFrame();
    EXPECT_TRUE(internal.expired());
    backend.destroyTexture(id);
}

TEST_F(CanvasRendererTest, AllKindsOfShapesShareOneDraw)
{
    auto image = makeImage();
    auto other = makeImage();
    for (int i = 0; i < 3; i++) {
        canvas->rect({0, 0}, 40, 30, TRANSPARENT, BLUE);
        canvas->image({10, 10}, 8, 8, image);
        canvas->ellipse({14, 14}, 4, 4, TRANSPARENT, WHITE);
        canvas->text({20, 25}, 20, "Hi", RED);
        canvas->image({14, 14}, other);
        canvas->line({0, 14}, {13, 14}, GREEN);
    }
    canvas->endFrame();
    ASSERT_EQ(backend.frame.draws.size(), 1u);
    EXPECT_EQ(backend.frame.draws[0].vertexCount, backend.frame.vertices.size());
    EXPECT_EQ(backend.frame.draws[0].textures[3], NoTexture);
    EXPECT_EQ(backend.at(11, 11), RED);
    EXPECT_EQ(backend.at(13, 13), WHITE);
    EXPECT_EQ(backend.at(13, 14), GREEN);
    EXPECT_EQ(backend.at(14, 14), RED);
    EXPECT_EQ(backend.at(15, 14), GREEN);
    EXPECT_EQ(backend.at(1, 1), BLUE);
    backend.destroyTexture(image.textureIndex());
    backend.destroyTexture(other.textureIndex());
}

TEST_F(CanvasRendererTest, StartsANewDrawWhenItsTexturesAreFull)
{
    std::vector<Image> images;
    for (int i = 0; i < 20; i++) {
        images.push_back(makeImage());
    }
    auto drawAll = [&] {
        for (int i = 0; i < 40; i++) {
            canvas->image({i, i % 7}, 1, 1, images[i % 20], {i % 2, i / 2 % 2}, 1, 1);
        }
        canvas->endFrame();
        const Color colors[] = {RED, GREEN, BLUE, WHITE};
        for (int i = 0; i < 40; i++) {
            EXPECT_EQ(backend.at(i, i % 7), colors[i % 4]) << i;
        }
        return backend.frame.draws;
    };
    auto first = drawAll();
    ASSERT_EQ(first.size(), 3u); // images 0 to 15, 16 to 11 and 12 to 19
    EXPECT_EQ(first[0].vertexCount, 16u * 6);
    EXPECT_EQ(first[1].firstVertex, 16u * 6);

    // The same textures again, so the back end doesn't have to make new groups of them
    canvas->beginFrame(40, 30);
    auto second = drawAll();
    ASSERT_EQ(second.size(), 3u);
    for (int i = 0; i < 3; i++) {
        EXPECT_EQ(first[i].textures, second[i].textures);
    }
    for (auto& image : images) {
        backend.destroyTexture(image.textureIndex());
    }
}

TEST_F(CanvasRendererTest, KeepsTexturesInTheSamePlaceInAnyOrder)
{
    std::vector<Image> images;
    for (int i = 0; i < 16; i++) {
        images.push_back(makeImage());
        canvas->image({i, 0}, images.back());
    }
    canvas->pushClip(0, 0, 10, 10, false);
    canvas->image({0, 0}, images[5]); // another draw, which could have only this texture
    canvas->endFrame();
    ASSERT_EQ(backend.frame.draws.size(), 2u);
    auto textures = backend.frame.draws[0].textures;
    EXPECT_EQ(backend.frame.draws[1].textures, textures);

    canvas->beginFrame(40, 30);
    for (int i = 15; i >= 0; i--) {
        canvas->image({i, 0}, images[i]);
    }
    canvas->endFrame();
    ASSERT_EQ(backend.frame.draws.size(), 1u);
    EXPECT_EQ(backend.frame.draws[0].textures, textures);

    // The place of an image that isn't drawn any more is free one frame later
    backend.destroyTexture(images[0].textureIndex());
    images[0] = makeImage();
    for (int frame = 0; frame < 2; frame++) {
        canvas->beginFrame(40, 30);
        for (int i = frame == 0 ? 1 : 0; i < 16; i++) {
            canvas->image({i, 0}, images[i]);
        }
        canvas->endFrame();
        EXPECT_EQ(backend.frame.draws.size(), 1u);
    }
    for (auto& image : images) {
        backend.destroyTexture(image.textureIndex());
    }
}

TEST_F(CanvasRendererTest, BackgroundStaysBetweenFrames)
{
    canvas->setBackground(BLUE);
    canvas->endFrame();
    EXPECT_EQ(backend.at(0, 0), BLUE);
    canvas->beginFrame(10, 10);
    canvas->endFrame();
    EXPECT_EQ(backend.at(9, 9), BLUE);
}
