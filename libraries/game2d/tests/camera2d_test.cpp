#include "game2dfixture.h"

using namespace mssm;

using Camera2dTest = Game2dTest; // the canvas is 40 x 30

namespace {

void expectVec(Vec2d actual, Vec2d expected)
{
    EXPECT_NEAR(actual.x, expected.x, 1e-9);
    EXPECT_NEAR(actual.y, expected.y, 1e-9);
}

} // namespace

TEST_F(Camera2dTest, StartsLikeTheCanvas)
{
    Camera2d camera(*canvas);
    expectVec(camera.toScreen({7, 8}), {7, 8});
    camera.rect({5, 6}, 10, 4, TRANSPARENT, RED);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 40);
    EXPECT_EQ(backend.at(5, 6), RED);
}

TEST_F(Camera2dTest, ConvertsPositionsBothWays)
{
    Camera2d camera(*canvas);
    camera.zoom = 2;
    camera.follow({100, 50});
    expectVec(camera.toScreen({100, 50}), {20, 15});
    expectVec(camera.toScreen({101, 52}), {22, 19});
    expectVec(camera.toWorld(camera.toScreen({93, 41})), {93, 41});
    expectVec(camera.view().corner, {90, 42.5});
    EXPECT_DOUBLE_EQ(camera.view().w, 20);
    EXPECT_DOUBLE_EQ(camera.view().h, 15);
}

TEST_F(Camera2dTest, ScrollsAndZoomsShapes)
{
    Camera2d camera(*canvas);
    camera.zoom = 2;
    camera.follow({100, 50});
    camera.rect({100, 50}, 3, 2, TRANSPARENT, RED);
    camera.polygon({{90, 43}, {92, 43}, {92, 45}, {90, 45}}, TRANSPARENT, GREEN);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 6 * 4 + 4 * 4);
    EXPECT_EQ(backend.at(20, 15), RED);
    EXPECT_EQ(backend.at(25, 18), RED);
    EXPECT_EQ(backend.at(0, 1), GREEN);
    EXPECT_EQ(backend.at(3, 4), GREEN);
}

TEST_F(Camera2dTest, ScrollsAndZoomsSprites)
{
    Camera2d camera(*canvas);
    camera.zoom = 2;
    camera.follow({100, 50});
    Sprite sprite(makeSheet(), {100, 50});
    sprite.scale = 2;
    sprite.draw(camera);
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 8 * 8);
    EXPECT_EQ(backend.at(16, 11), RED);
    EXPECT_EQ(backend.at(23, 18), WHITE);
}

TEST_F(Camera2dTest, TextWidthIsInTheWorld)
{
    Camera2d camera(*canvas);
    camera.zoom = 2;
    EXPECT_NEAR(camera.textWidth(20, "Hello"), canvas->textWidth(40, "Hello") / 2, 1e-6);
}

TEST_F(Camera2dTest, StaysInsideTheWorld)
{
    Camera2d camera(*canvas);
    camera.follow({5, 500});
    camera.keepInside({{0, 0}, 200, 100});
    expectVec(camera.center, {20, 85});

    // A world smaller than the window
    camera.keepInside({{0, 0}, 10, 10});
    expectVec(camera.center, {5, 5});

    // Zoomed in, there's more room to move
    camera.zoom = 2;
    camera.follow({0, 0});
    camera.keepInside({{0, 0}, 200, 100});
    expectVec(camera.center, {10, 7.5});
}

TEST_F(Camera2dTest, GlidesTheSameForAnyFrameRate)
{
    Camera2d slow(*canvas);
    Camera2d fast(*canvas);
    slow.glideTo({100, 100}, 0.2);
    for (int i = 0; i < 20; i++) {
        fast.glideTo({100, 100}, 0.01);
    }
    expectVec(slow.center, fast.center);
    EXPECT_GT(slow.center.x, 20);
    EXPECT_LT(slow.center.x, 100);
}

TEST_F(Camera2dTest, ScrollsAndZoomsEffects)
{
    // It draws an effect like any other shape, in the color of its vertices
    class WithEffects : public SoftwareBackend
    {
    public:
        bool hasEffects() const override { return true; }
        CanvasEffect createEffect(const std::string&, const std::string&, EffectBlend) override { return {1, 0}; }
    } effectBackend;
    CanvasRenderer effectCanvas(effectBackend);
    effectCanvas.beginFrame(40, 30);
    Camera2d camera(effectCanvas);
    EXPECT_TRUE(camera.hasEffects());
    EXPECT_FALSE(canvas->hasEffects());
    Effect effect = Effect::fromText(camera, "");
    camera.zoom = 2;
    camera.follow({100, 50});
    camera.effect({100, 50}, 3, 2, effect);
    effectCanvas.endFrame();
    EXPECT_EQ(effectBackend.numDrawn(), 6 * 4);
    EXPECT_EQ(effectBackend.at(20, 15), WHITE);
    EXPECT_EQ(effectBackend.at(25, 18), WHITE);
}
