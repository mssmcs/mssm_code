#include "canvasimageloader.h"
#include "canvasrenderer.h"
#include "game2d.h"
#include "paths.h"
#include "softwarebackend.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace mssm;
namespace fs = std::filesystem;

// Draws on a 40 x 30 black canvas
class SpriteTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    std::string file = (fs::temp_directory_path() / "game2d_sprite_test.png").string();
    SoftwareBackend backend;
    CanvasImageLoader loader{backend};
    std::unique_ptr<CanvasRenderer> canvas;

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<CanvasRenderer>(backend);
        canvas->beginFrame(40, 30);

        // Six frames of 2 x 2 pixels, in 3 columns. Each one's left half has a color of its
        // own, and its right half is white.
        Image image(loader, 6, 4, WHITE, true);
        const Color colors[] = {RED, GREEN, BLUE, YELLOW, CYAN, PURPLE};
        for (int i = 0; i < 6; i++) {
            for (int y = 0; y < 2; y++) {
                image.setPixel(i % 3 * 2, i / 3 * 2 + y, colors[i]);
            }
        }
        image.save(file);
    }
    void TearDown() override
    {
        canvas.reset();
        EXPECT_TRUE(backend.textures.empty()) << "a texture was not destroyed";
        fs::remove_all(assets);
        fs::remove(file);
    }

    SpriteSheet makeSheet() { return SpriteSheet(loader, file, 2, 2, ImageStyle::pixelArt); }
};

TEST_F(SpriteTest, SheetCountsItsFrames)
{
    EXPECT_EQ(makeSheet().frameCount(), 6);
    SpriteSheet whole(loader, file);
    EXPECT_EQ(whole.frameCount(), 1);
    EXPECT_EQ(whole.frameWidth(), 6);
    EXPECT_EQ(whole.frameHeight(), 4);
}

TEST_F(SpriteTest, SaysWhatIsWrongWithFrames)
{
    EXPECT_THROW(SpriteSheet(loader, file, 0, 2), std::runtime_error);
    EXPECT_THROW(SpriteSheet(loader, file, 7, 2), std::runtime_error);
    Sprite sprite(makeSheet());
    EXPECT_THROW(sprite.showFrame(6), std::runtime_error);
    EXPECT_THROW(sprite.play({4, 6}), std::runtime_error);
    EXPECT_EQ(sprite.currentFrame(), 0);
}

TEST_F(SpriteTest, DrawsFrameCenteredAndScaled)
{
    Sprite sprite(makeSheet(), {20, 15});
    sprite.scale = 5;
    sprite.showFrame(4); // second row
    sprite.draw(*canvas);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 100);
    EXPECT_EQ(backend.at(15, 10), CYAN);
    EXPECT_EQ(backend.at(19, 19), CYAN);
    EXPECT_EQ(backend.at(20, 10), WHITE);
    EXPECT_EQ(backend.at(24, 19), WHITE);
}

TEST_F(SpriteTest, FlipsAndTurnsInPlace)
{
    Sprite flipped(makeSheet(), {10, 15});
    flipped.scale = 5;
    flipped.flipX = true;
    flipped.draw(*canvas);

    Sprite turned(makeSheet(), {30, 15});
    turned.scale = 5;
    turned.angle = std::numbers::pi / 2; // clockwise, so the left half is now on top
    turned.draw(*canvas);

    canvas->endFrame();
    EXPECT_EQ(backend.at(6, 15), WHITE);
    EXPECT_EQ(backend.at(13, 15), RED);
    EXPECT_EQ(backend.at(30, 11), RED);
    EXPECT_EQ(backend.at(30, 18), WHITE);
}

TEST_F(SpriteTest, MovesByVelocity)
{
    Sprite sprite(makeSheet(), {10, 20});
    sprite.velocity = {100, -40};
    sprite.update(0.5);
    EXPECT_DOUBLE_EQ(sprite.pos.x, 60);
    EXPECT_DOUBLE_EQ(sprite.pos.y, 0);
}

TEST_F(SpriteTest, AnimationLoops)
{
    Sprite sprite(makeSheet());
    Animation animation{2, 4, 4}; // a frame lasts 0.25 seconds
    std::vector<int> frames;
    for (int i = 0; i < 7; i++) {
        sprite.play(animation); // calling it again doesn't start over
        frames.push_back(sprite.currentFrame());
        sprite.update(0.25);
    }
    EXPECT_EQ(frames, (std::vector{2, 3, 4, 2, 3, 4, 2}));
    EXPECT_FALSE(sprite.animationDone());
}

TEST_F(SpriteTest, AnimationThatDoesNotLoopStopsAtItsLastFrame)
{
    Sprite sprite(makeSheet());
    sprite.play({1, 2, 4, false});
    sprite.update(0.25);
    EXPECT_EQ(sprite.currentFrame(), 2);
    EXPECT_FALSE(sprite.animationDone()); // the last frame is still to be seen
    sprite.update(0.25);
    EXPECT_TRUE(sprite.animationDone());
    sprite.update(100);
    EXPECT_EQ(sprite.currentFrame(), 2);
}

TEST_F(SpriteTest, BoxAndCircleFollowScaleAndHitScale)
{
    Sprite sprite(makeSheet(), {50, 60});
    sprite.scale = 10;
    sprite.hitScale = 0.5;
    EXPECT_DOUBLE_EQ(sprite.width(), 20);
    EXPECT_DOUBLE_EQ(sprite.box().corner.x, 45);
    EXPECT_DOUBLE_EQ(sprite.box().corner.y, 55);
    EXPECT_DOUBLE_EQ(sprite.box().w, 10);
    EXPECT_DOUBLE_EQ(sprite.circle().radius, 5);
    EXPECT_TRUE(sprite.contains({46, 56}));
    EXPECT_FALSE(sprite.contains({44, 56}));

    Sprite other = sprite;
    other.pos.x += 9;
    EXPECT_TRUE(sprite.touches(other));
    other.pos.x += 2;
    EXPECT_FALSE(sprite.touches(other));
}

TEST_F(SpriteTest, SpritesCanBeErasedFromVector)
{
    std::vector<Sprite> sprites;
    for (int i = 0; i < 4; i++) {
        sprites.emplace_back(makeSheet(), Vec2d{i * 10, 0});
    }
    EXPECT_EQ(std::erase_if(sprites, [](const Sprite& s) { return s.pos.x == 10; }), 1u);
    ASSERT_EQ(sprites.size(), 3u);
    EXPECT_EQ(sprites[1].pos.x, 20);
}
