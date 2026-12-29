#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "canvasbackendtest.h"
#include "canvasimageloader.h"

using namespace mssm;

// The shaders are in WGSL, so a back end that uses another language needs its own
class CanvasBackendEffectTest : public CanvasBackendTest
{
protected:
    std::unique_ptr<CanvasImageLoader> loader;

    void SetUp() override
    {
        CanvasBackendTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        if (!canvas->hasEffects()) {
            GTEST_SKIP() << "This back end has no effects";
        }
        loader = std::make_unique<CanvasImageLoader>(backend());
    }

    Effect make(const std::string& code, EffectBlend blend = EffectBlend::over) { return Effect::fromText(*canvas, code, blend); }

    // All in one color, which is the first number
    Effect makePlain(EffectBlend blend = EffectBlend::over)
    {
        return make("@group(1) @binding(0) var<uniform> color: vec4f;\n"
                    "fn effect(uv: vec2f) -> vec4f { return color; }", blend);
    }

    // The message about a mistake in the code
    std::string mistakeIn(const std::string& code)
    {
        try {
            make(code);
        }
        catch (const std::runtime_error& e) {
            return e.what();
        }
        return "";
    }
};

static bool isClose(const Color& a, const Color& b, int most)
{
    return std::abs(a.r - b.r) <= most && std::abs(a.g - b.g) <= most && std::abs(a.b - b.b) <= most;
}

TEST_F(CanvasBackendTest, SaysWhetherItHasEffects)
{
    const std::string code = "fn effect(uv: vec2f) -> vec4f { return vec4f(uv, 0.0, 1.0); }";
    if (canvas->hasEffects()) {
        EXPECT_NO_THROW(Effect::fromText(*canvas, code));
    }
    else {
        EXPECT_THROW(Effect::fromText(*canvas, code), std::runtime_error);
    }
}

// Parts of the pictures that Fate's own code painted, 4 x 4 of its tiles
TEST_F(CanvasBackendEffectTest, SpreadingInkLooksAsExpected)
{
    const std::string folder = (assets / "effects").string() + "/";
    Effect ink(*canvas, folder + "spreading_ink.wgsl");
    std::vector<Image> images;
    for (const char* name : {"paper", "ink", "paint", "flow", "state_1"}) {
        images.emplace_back(*loader, folder + name + ".png");
    }

    for (int state = 1; state <= 4; state++) {
        images.back().load(folder + "state_" + std::to_string(state) + ".png");
        canvas->beginFrame(96, 96);
        canvas->effect({0, 0}, 96, 96, ink, images);
        pixels = screen->draw(96, 96, [&] { canvas->endFrame(); });

        for (int other = 1; other <= 4; other++) {
            Image expected(*loader, folder + "expected_" + std::to_string(other) + ".png", true);
            int numWrong = 0;
            for (int i = 0; i < 96 * 96; i++) {
                numWrong += isClose(pixels[i], expected.pixels()[i], 6) ? 0 : 1;
            }
            if (other == state) {
                EXPECT_EQ(numWrong, 0) << "state " << state;
            }
            else {
                EXPECT_GT(numWrong, 900) << "state " << state << " looks like " << other;
            }
        }
    }
}

// Graphics and Graphics3d pass everything on to the canvas this way
TEST_F(CanvasBackendEffectTest, WorksThroughTheWrappers)
{
    Canvas2dWrapper flat(canvas.get());
    Canvas3dWrapper deep(canvas.get());
    int             x = 0;
    for (Canvas2d* wrapper : {static_cast<Canvas2d*>(&flat), static_cast<Canvas2d*>(&deep)}) {
        ASSERT_TRUE(wrapper->hasEffects());
        Effect effect = Effect::fromText(*wrapper, "fn effect(uv: vec2f) -> vec4f { return vec4f(0.0, 1.0, 0.0, 1.0); }");
        wrapper->effect({x, 0}, 10, 10, effect);
        x += 20;
    }
    finish();
    EXPECT_EQ(numDrawn(), 2 * 10 * 10);
    EXPECT_EQ(at(5, 5), GREEN);
    EXPECT_EQ(at(25, 5), GREEN);
}

TEST_F(CanvasBackendEffectTest, GoesFromTheTopLeftToTheBottomRight)
{
    Effect effect = make("fn effect(uv: vec2f) -> vec4f { return vec4f(uv, 0.0, 1.0); }");
    canvas->effect({10, 20}, 50, 20, effect);
    finish();
    EXPECT_EQ(numDrawn(), 50 * 20);
    EXPECT_TRUE(isClose(at(10, 20), Color(3, 6, 0), 1));
    EXPECT_TRUE(isClose(at(59, 20), Color(252, 6, 0), 1));
    EXPECT_TRUE(isClose(at(10, 39), Color(3, 249, 0), 1));
}

TEST_F(CanvasBackendEffectTest, StaysInOrderWithEverythingElse)
{
    Effect plain = makePlain();
    Image  image(*loader, 10, 10, GREEN);
    canvas->rect({0, 0}, 40, 40, TRANSPARENT, RED);
    canvas->image({0, 0}, image);
    canvas->effect({5, 0}, 30, 40, plain, {}, {0.0f, 0.0f, 1.0f, 1.0f});
    canvas->image({10, 0}, image);
    canvas->ellipse({25, 25}, 10, 10, TRANSPARENT, WHITE);
    canvas->text({5, 40}, 30, "I", RED);
    canvas->effect({24, 24}, 2, 2, plain, {}, {1.0f, 1.0f, 0.0f, 1.0f});
    finish();
    EXPECT_EQ(at(2, 2), GREEN);
    EXPECT_EQ(at(2, 20), RED);
    EXPECT_EQ(at(7, 2), BLUE);
    EXPECT_EQ(at(12, 2), GREEN);
    EXPECT_EQ(at(22, 25), WHITE);
    EXPECT_EQ(at(25, 25), YELLOW);
    EXPECT_EQ(at(37, 20), RED);
    int numRed = 0;
    for (int y = 0; y < 40; y++) {
        for (int x = 5; x < 20; x++) {
            numRed += at(x, y) == RED ? 1 : 0;
        }
    }
    EXPECT_GT(numRed, 20) << "the text is on top";
}

TEST_F(CanvasBackendEffectTest, IsClipped)
{
    Effect plain = makePlain();
    canvas->pushClip(10, 10, 20, 5, false);
    canvas->effect({0, 0}, 100, 60, plain, {}, {1.0f, 0.0f, 0.0f, 1.0f});
    canvas->popClip();
    canvas->pushClip(200, 10, 20, 5, false);
    canvas->effect({0, 0}, 100, 60, plain, {}, {1.0f, 0.0f, 0.0f, 1.0f});
    canvas->popClip();
    canvas->rect({50, 50}, 1, 1, TRANSPARENT, GREEN);
    finish();
    EXPECT_EQ(at(10, 10), RED);
    EXPECT_EQ(at(29, 14), RED);
    EXPECT_EQ(at(30, 12), BLACK);
    EXPECT_EQ(at(15, 15), BLACK);
    EXPECT_EQ(at(8, 12), BLACK);
    EXPECT_EQ(at(50, 50), GREEN);
}

TEST_F(CanvasBackendEffectTest, BlendsSeeThroughColors)
{
    Effect plain = makePlain();
    canvas->setBackground(Color(0, 0, 200));
    canvas->effect({0, 0}, 10, 10, plain, {}, {1.0f, 0.0f, 0.0f, 0.25f});
    finish();
    EXPECT_TRUE(isClose(at(5, 5), Color(64, 0, 150), 1));
    EXPECT_EQ(at(5, 5).a, 255);
}

TEST_F(CanvasBackendEffectTest, LightMakesThingsDarkerOrBrighter)
{
    Effect light = makePlain(EffectBlend::light);
    canvas->setBackground(Color(100, 80, 200));
    canvas->effect({0, 0}, 10, 10, light, {}, {0.0f, 0.0f, 0.0f, 1.0f});
    canvas->effect({10, 0}, 10, 10, light, {}, {0.5f, 1.0f, 1.5f, 1.0f});
    canvas->effect({20, 0}, 10, 10, light, {}, {2.0f, 2.0f, 5.0f, 0.0f});
    finish();
    EXPECT_EQ(at(5, 5), BLACK);
    EXPECT_TRUE(isClose(at(15, 5), Color(50, 80, 255), 1));
    EXPECT_TRUE(isClose(at(25, 5), Color(200, 160, 255), 1));
    EXPECT_EQ(at(25, 5).a, 255);
    EXPECT_EQ(at(35, 5), Color(100, 80, 200));
}

TEST_F(CanvasBackendEffectTest, UsesAllPixelsOfHighResolutionScreens)
{
    // A stripe for each real pixel
    Effect stripes = make("fn effect(uv: vec2f) -> vec4f { let x = i32(floor(uv.x * 20.0)); return vec4f(f32(x % 2), 0.0, 0.0, 1.0); }");
    canvas->effect({10, 10}, 10, 5, stripes);
    finish(2);
    for (int x = 20; x < 40; x++) {
        ASSERT_EQ(at(x, 20), x % 2 == 1 ? RED : BLACK);
        ASSERT_EQ(at(x, 29), x % 2 == 1 ? RED : BLACK);
    }
    EXPECT_EQ(at(41, 20), BLACK);
    EXPECT_EQ(at(21, 30), BLACK);
}

TEST_F(CanvasBackendEffectTest, NumbersAndImagesDifferBetweenRectanglesAndFrames)
{
    struct Settings {
        float left, top; // a vec2f
        float amount;
        float unused;
        float color[4];
    };
    Effect mix = make("struct Settings { corner: vec2f, amount: f32, color: vec4f }\n"
                      "@group(0) @binding(0) var smoothSampler: sampler;\n"
                      "@group(0) @binding(1) var picture: texture_2d<f32>;\n"
                      "@group(1) @binding(0) var<uniform> settings: Settings;\n"
                      "fn effect(uv: vec2f) -> vec4f {\n"
                      "    return textureSampleLevel(picture, smoothSampler, uv, 0.0) * settings.amount + settings.color + vec4f(0.0, 0.0, settings.corner.y, 0.0);\n"
                      "}");
    Effect plain = makePlain();
    std::vector<Image> images;
    for (int i = 0; i < 40; i++) {
        images.emplace_back(*loader, 1, 1, Color(200, 5 * i, 0));
    }
    for (int frame : {0, 1, 2}) {
        int count = frame == 1 ? 40 : 10;
        canvas->beginFrame(100, 60);
        for (int i = 0; i < count; i++) {
            Settings settings{0, frame * 0.2f, i % 2 == 0 ? 1.0f : 0.5f, 0, {0, 0, 0, 1}};
            canvas->effect({2 * i, 0}, 2, 2, mix, {images[(i + frame) % 40]}, settings);
            canvas->effect({2 * i, 10}, 2, 2, plain, {}, std::vector<float>{0, i / 51.0f, 1, 1});
        }
        finish();
        EXPECT_EQ(numDrawn(), count * 8);
        for (int i = 0; i < count; i++) {
            int part = i % 2 == 0 ? 1 : 2;
            ASSERT_TRUE(isClose(at(2 * i + 1, 1), Color(200 / part, 5 * ((i + frame) % 40) / part, 51 * frame), 1)) << i << " in frame " << frame;
            ASSERT_TRUE(isClose(at(2 * i, 11), Color(0, 5 * i, 255), 1)) << i << " in frame " << frame;
        }
    }
}

TEST_F(CanvasBackendEffectTest, MissingNumbersAreZero)
{
    Effect plain = makePlain();
    canvas->effect({0, 0}, 10, 10, plain, {}, {1.0f, 1.0f, 1.0f, 1.0f});
    canvas->effect({0, 0}, 10, 10, plain, {}, {1.0f});
    canvas->effect({20, 0}, 10, 10, plain);
    finish();
    EXPECT_EQ(at(5, 5), WHITE); // the second one is see-through
    EXPECT_EQ(at(25, 5), BLACK);
}

TEST_F(CanvasBackendEffectTest, ShowsChangedPixels)
{
    Effect show = make("@group(0) @binding(0) var smoothSampler: sampler;\n"
                       "@group(0) @binding(1) var picture: texture_2d<f32>;\n"
                       "fn effect(uv: vec2f) -> vec4f { return textureSampleLevel(picture, smoothSampler, uv, 0.0); }");
    Image image(*loader, 2, 1, {BLACK, BLUE}, true);
    for (Color color : {RED, GREEN}) {
        image.setPixel(0, 0, color);
        image.updatePixels();
        canvas->beginFrame(100, 60);
        canvas->effect({0, 0}, 20, 10, show, {image});
        finish();
        EXPECT_EQ(at(0, 5), color);
        EXPECT_EQ(at(19, 5), BLUE);
        EXPECT_NEAR(at(9, 5).b, 115, 15); // smooth
    }
}

TEST_F(CanvasBackendEffectTest, WorksWithSmoothEdgesOffAndIn3D)
{
    auto plain = std::make_unique<Effect>(makePlain());
    for (bool smooth : {true, false, true}) {
        for (bool has3d : {false, true}) {
            canvas->setSmoothEdges(smooth);
            canvas->beginFrame(100, 60);
            canvas->effect({0, 0}, 20, 10, *plain, {}, {1.0f, 0.0f, 0.0f, 1.0f});
            if (has3d) {
                canvas->setCameraParams({0, 0, 5}, {0, 0, 0}, {0, 1, 0}, 0.1, 100);
                canvas->line3d({-1, 0, 0}, {1, 0, 0}, WHITE);
            }
            canvas->effect({45, 25}, 10, 10, *plain, {}, {0.0f, 1.0f, 0.0f, 1.0f});
            finish();
            EXPECT_EQ(at(5, 5), RED);
            EXPECT_EQ(at(50, 30), GREEN);
            EXPECT_EQ(numDrawn() > 300, has3d);
        }
    }
    // It can go away before the frame is drawn
    canvas->beginFrame(100, 60);
    canvas->effect({0, 0}, 20, 10, *plain, {}, {1.0f, 0.0f, 0.0f, 1.0f});
    plain.reset();
    finish();
    EXPECT_EQ(at(5, 5), RED);
}

TEST_F(CanvasBackendEffectTest, SaysWhereAMistakeIs)
{
    std::string message = mistakeIn("fn effect(uv: vec2f) -> vec4f {\n    let x = uw.x;\n    return vec4f(x);\n}");
    EXPECT_NE(message.find("uw"), std::string::npos) << message;
    EXPECT_NE(message.find("line 2"), std::string::npos) << message;

    message = mistakeIn("fn effect(uv: vec2f) -> vec4f {\n    return vec4f(uv, 0.0, 1.0)\n}");
    EXPECT_NE(message.find("line 3"), std::string::npos) << message;
    EXPECT_TRUE(std::ranges::all_of(message, [](char c) { return c == '\n' || (c >= ' ' && c <= '~'); })) << message;

    // The function is there, but in a comment
    message = mistakeIn("/* fn effect(uv: vec2f) -> vec4f */ fn efect(uv: vec2f) -> vec4f { return vec4f(1.0); }");
    EXPECT_NE(message.find("fn effect(uv: vec2f) -> vec4f"), std::string::npos) << message;
    message = mistakeIn("fn effect(uv: vec2f) -> vec3f { return vec3f(1.0); }");
    EXPECT_NE(message.find("return a vec4f"), std::string::npos) << message;

    message = mistakeIn("@group(0) @binding(9) var picture: texture_2d<f32>;\nfn effect(uv: vec2f) -> vec4f { return textureLoad(picture, vec2i(0), 0); }");
    EXPECT_NE(message.find("@group(0) @binding(1)"), std::string::npos) << message;
    message = mistakeIn("@group(1) @binding(0) var<uniform> many: array<vec4f, 65>;\nfn effect(uv: vec2f) -> vec4f { return many[i32(uv.x)]; }");
    EXPECT_NE(message.find("256 numbers"), std::string::npos) << message;

    // Everything still works after that
    canvas->effect({0, 0}, 10, 10, makePlain(), {}, {1.0f, 0.0f, 0.0f, 1.0f});
    finish();
    EXPECT_EQ(at(5, 5), RED);
}

TEST_F(CanvasBackendEffectTest, NeedsAllOfItsImages)
{
    Effect second = make("// @group(0) @binding(7) isn't there\n"
                         "@binding(2) @group(0) var second: texture_2d<f32>;\n"
                         "fn effect(uv: vec2f) -> vec4f { return textureLoad(second, vec2i(0), 0); }");
    Image red(*loader, 1, 1, RED);
    Image green(*loader, 1, 1, GREEN);
    EXPECT_THROW(canvas->effect({0, 0}, 10, 10, second, {red}), std::runtime_error);
    EXPECT_THROW(canvas->effect({0, 0}, 10, 10, second, std::vector<Image>(9, red)), std::runtime_error);
    EXPECT_THROW(canvas->effect({0, 0}, 10, 10, second, {red, green}, std::vector<float>(257)), std::runtime_error);
    canvas->effect({0, 0}, 10, 10, second, {red, green, red});
    finish();
    EXPECT_EQ(at(5, 5), GREEN);
}

TEST_F(CanvasBackendEffectTest, SaysWhichFileIsMissing)
{
    try {
        Effect missing(*canvas, "not_there.wgsl");
        FAIL() << "nothing was thrown";
    }
    catch (const std::runtime_error& e) {
        EXPECT_NE(std::string(e.what()).find("not_there.wgsl"), std::string::npos);
    }
}
