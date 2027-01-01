#include "canvasimageloader.h"
#include "canvasrenderer.h"
#include "paths.h"
#include "settingspanel.h"
#include "softwarebackend.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <gtest/gtest.h>
#include <tuple>

using namespace mssm;
namespace fs = std::filesystem;

namespace {

constexpr int windowWidth = 400;
constexpr int windowHeight = 400;

// A window that isn't on the screen. It gets its events from the test.
class TestWindow : public CoreWindow
{
public:
    bool hasQuality{false};
    bool hasQualitySettings() const override { return hasQuality; }

    std::vector<Event> nextEvents;

    TestWindow() : CoreWindow{"Test", windowWidth, windowHeight} {}
    void setCursor(CoreWindowCursor) override {}
protected:
    void configure() override {}
    void lateConfigure() override {}
    bool shouldClose() const override { return false; }
    void handleToggleFullScreen() override {}
    void handleCaptureMouse(bool) override {}
    void pollEvents() override
    {
        for (const Event& e : nextEvents) {
            if (e.evtType == EvtType::MouseMove || e.evtType == EvtType::MousePress || e.evtType == EvtType::MouseRelease) {
                setMousePos(e.x, e.y);
            }
            postEvent(e.x, e.y, e.evtType, e.mods, e.arg);
        }
        nextEvents.clear();
    }
    bool beginDrawing(bool) override { return true; }
    void endDrawing(bool) override {}
};

// The part of a program's Graphics object that Widgets needs
class TestGraphics : public Canvas2dWrapper
{
    TestWindow& window;
public:
    TestGraphics(TestWindow& window, Canvas2d& canvas) : Canvas2dWrapper{&canvas}, window{window} {}
    CoreWindow* getWindow() { return &window; }
};

struct TestGraphics3d : TestGraphics {
    using TestGraphics::TestGraphics;
    void setShadowDistance(double) {}
};

} // namespace

class WidgetsTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    std::unique_ptr<CanvasRenderer> canvas;
    TestWindow window;
    std::unique_ptr<TestGraphics> g;

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        fs::copy(SKINS_DIR, assets / "skins");
        canvas = std::make_unique<CanvasRenderer>(backend);
        canvas->beginFrame(windowWidth, windowHeight);
        g = std::make_unique<TestGraphics>(window, *canvas);
    }
    void TearDown() override
    {
        g.reset();
        canvas.reset();
        fs::remove_all(assets);
    }

    void startFrame(std::vector<Event> events = {})
    {
        window.nextEvents = std::move(events);
        window.update(true);
        canvas->beginFrame(windowWidth, windowHeight);
    }

    void frame(Widgets& ui, std::vector<Event> events = {})
    {
        startFrame(std::move(events));
        ui.draw();
        canvas->endFrame();
    }

    static Event press(Vec2d p) { return {EvtType::MousePress, int(p.x), int(p.y), ModKey::None, 0}; }
    static Event release(Vec2d p) { return {EvtType::MouseRelease, int(p.x), int(p.y), ModKey::None, 0}; }
    static Event drag(Vec2d p) { return {EvtType::MouseMove, int(p.x), int(p.y), ModKey::None, 1}; }
    static Event move(Vec2d p) { return {EvtType::MouseMove, int(p.x), int(p.y), ModKey::None, 0}; }
    static Event wheel(Vec2d p, int delta) { return {EvtType::MouseWheel, int(p.x), int(p.y), ModKey::None, delta}; }
    static Event key(Key k, ModKey mods = ModKey::None) { return {EvtType::KeyPress, 0, 0, mods, int(k)}; }

    // What a window sends when the user types a character with this key
    static std::vector<Event> type(Key k, char character)
    {
        return {key(k), {EvtType::TextInput, 0, 0, ModKey::None, character}};
    }

    void click(Widgets& ui, Vec2d pos)
    {
        frame(ui, {press(pos)});
        frame(ui, {release(pos)});
    }
};

namespace {

const Vec2d firstRow{60, 32};    // on the first widget of a panel in the top left corner
const Vec2d belowCaption{60, 58}; // on a slider or text box in the first row, which has its name above it
const Vec2d outside{350, 250};

TEST_F(WidgetsTest, ButtonRunsItsAction)
{
    int presses = 0;
    Widgets ui(*g, Corner::topLeft, VStack{Button{"Restart", [&] { presses++; }}});
    frame(ui);
    click(ui, firstRow);
    EXPECT_EQ(presses, 1);
    click(ui, outside);
    EXPECT_EQ(presses, 1);
}

TEST_F(WidgetsTest, CheckBoxAndVariableFollowEachOther)
{
    bool sound = true;
    Widgets ui(*g, Corner::topLeft, VStack{CheckBox{"Sound", &sound}});
    frame(ui);
    click(ui, firstRow);
    EXPECT_FALSE(sound);
    sound = true; // the program changes it
    click(ui, firstRow);
    EXPECT_FALSE(sound);
    click(ui, firstRow);
    EXPECT_TRUE(sound);
}

TEST_F(WidgetsTest, SliderAndVariableFollowEachOther)
{
    double speed = 0;
    Widgets ui(*g, Corner::topLeft, VStack{Slider{"Speed", &speed, 0, 10}});
    frame(ui);
    frame(ui, {press(belowCaption)});
    frame(ui, {drag(belowCaption + Vec2d{50, 0})});
    EXPECT_GT(speed, 2);
    EXPECT_LT(speed, 5);
    frame(ui, {drag(belowCaption + Vec2d{1000, 0})});
    EXPECT_DOUBLE_EQ(speed, 10);
    frame(ui, {release(belowCaption)});

    speed = 5; // the program changes it
    frame(ui, {wheel(belowCaption, 1)});
    EXPECT_DOUBLE_EQ(speed, 4);
}

TEST_F(WidgetsTest, SliderKeepsWholeNumbersWhole)
{
    int lives = 3;
    Widgets ui(*g, Corner::topLeft, VStack{Slider{"Lives", &lives, 1, 5}});
    frame(ui);
    frame(ui, {wheel(belowCaption, 1)});
    EXPECT_EQ(lives, 2);
    frame(ui, {wheel(belowCaption, -1)});
    frame(ui, {wheel(belowCaption, -1)});
    EXPECT_EQ(lives, 4);
}

TEST_F(WidgetsTest, SliderDoesNotChangeAValueOutsideItsRange)
{
    double speed = 50;
    Widgets ui(*g, Corner::topLeft, VStack{Slider{"Speed", &speed, 0, 10}});
    frame(ui, {move(belowCaption)});
    frame(ui);
    EXPECT_DOUBLE_EQ(speed, 50);
}

TEST_F(WidgetsTest, DraggingFromTheGameOntoASliderDoesNotMoveIt)
{
    double speed = 5;
    Widgets ui(*g, Corner::topLeft, VStack{Slider{"Speed", &speed, 0, 10}});
    frame(ui);
    frame(ui, {press(outside)});
    frame(ui, {drag(belowCaption)});
    EXPECT_DOUBLE_EQ(speed, 5);
    EXPECT_FALSE(ui.usesMouse()); // the drag belongs to the game
}

TEST_F(WidgetsTest, TextBoxAndVariableFollowEachOther)
{
    std::string name = "Al";
    Widgets ui(*g, Corner::topLeft, VStack{TextBox{"Name", &name}});
    frame(ui);
    frame(ui, type('B', 'b'));
    EXPECT_EQ(name, "Al"); // nobody clicked on it yet
    EXPECT_FALSE(ui.usesKeyboard());

    click(ui, belowCaption + Vec2d{100, 0});
    EXPECT_TRUE(ui.usesKeyboard());
    frame(ui, type('B', 'B'));
    frame(ui, type('1', '!'));
    EXPECT_EQ(name, "AlB!");
    frame(ui, {key(Key::Backspace)});
    EXPECT_EQ(name, "AlB");

    name = ""; // the program changes it
    frame(ui);
    frame(ui, type('X', 'x'));
    EXPECT_EQ(name, "x");
}

TEST_F(WidgetsTest, TextBoxIgnoresCharactersItCannotHold)
{
    std::string name = "Al";
    Widgets ui(*g, Corner::topLeft, VStack{TextBox{"Name", &name}});
    frame(ui);
    click(ui, belowCaption);
    frame(ui, {{EvtType::TextInput, 0, 0, ModKey::None, 0xE9}}); // e with an accent
    frame(ui, {{EvtType::TextInput, 0, 0, ModKey::None, 27}});
    EXPECT_EQ(name, "Al");
}

TEST_F(WidgetsTest, EnterOrAClickElsewhereEndsTyping)
{
    std::string name;
    Widgets ui(*g, Corner::topLeft, VStack{TextBox{"Name", &name}});
    frame(ui);
    click(ui, belowCaption);
    frame(ui, {key(Key::ENTER)});
    EXPECT_FALSE(ui.usesKeyboard());
    click(ui, belowCaption);
    EXPECT_TRUE(ui.usesKeyboard());
    click(ui, outside);
    EXPECT_FALSE(ui.usesKeyboard());
}

TEST_F(WidgetsTest, TellsTheGameWhichClicksAreItsOwn)
{
    Widgets ui(*g, Corner::topLeft, VStack{Label{"Hello"}});
    frame(ui);
    startFrame({press(firstRow)});
    EXPECT_TRUE(ui.usesMouse());
    ui.draw();
    startFrame({drag(outside)});
    EXPECT_TRUE(ui.usesMouse()); // it was pressed on the panel
    ui.draw();
    startFrame({release(outside)});
    EXPECT_TRUE(ui.usesMouse());
    ui.draw();
    startFrame({press(outside)});
    EXPECT_FALSE(ui.usesMouse());
}

TEST_F(WidgetsTest, DrawsEveryFrameAndShowsNewValues)
{
    int score = 0;
    Widgets ui(*g, Corner::topLeft, VStack{Label{"Score", &score}});
    frame(ui, {move(outside)});
    const auto first = backend.pixels;
    EXPECT_GT(backend.numDrawn(), 0);
    for (int i = 0; i < 3; i++) {
        frame(ui);
        EXPECT_TRUE(backend.pixels == first);
    }
    score = 7;
    frame(ui);
    EXPECT_FALSE(backend.pixels == first);
}

TEST_F(WidgetsTest, GoesInTheChosenCorner)
{
    const Color background = backend.frame.background;
    const std::vector<std::pair<Corner, Vec2d>> corners{
        {Corner::topLeft, {30, 20}}, {Corner::topRight, {370, 20}},
        {Corner::bottomLeft, {30, windowHeight - 20}}, {Corner::bottomRight, {370, windowHeight - 20}}};
    for (auto& [corner, inside] : corners) {
        Widgets ui(*g, corner, VStack{Label{"Hello"}});
        frame(ui);
        for (auto& [other, pos] : corners) {
            const bool drawn = !(backend.at(int(pos.x), int(pos.y)) == background);
            EXPECT_EQ(drawn, corner == other);
        }
    }
}

TEST_F(WidgetsTest, DrawsWithTheColorsOfTheTheme)
{
    double speed = 5;
    bool sound = true;
    Theme theme = Theme::light();
    theme.background = Color{200, 100, 50};
    theme.accent = Color{10, 200, 30};
    theme.corners = 0;
    Widgets ui(*g, Corner::topLeft, theme, VStack{Slider{"Speed", &speed, 0, 10}, CheckBox{"Sound", &sound}});
    frame(ui, {move(outside)});
    EXPECT_EQ(backend.at(14, 14), theme.background);

    auto count = [&](Color color) { return std::count(backend.pixels.begin(), backend.pixels.end(), color); };
    const auto halfway = count(theme.accent);
    EXPECT_GT(halfway, 0);
    speed = 10;
    frame(ui);
    EXPECT_GT(count(theme.accent), halfway); // more of the slider is filled
    speed = 5;
    sound = false;
    frame(ui);
    EXPECT_LT(count(theme.accent), halfway);
}

TEST_F(WidgetsTest, MainButtonWorksAndStandsOut)
{
    int presses = 0;
    Theme theme;
    Widgets plain(*g, Corner::topLeft, theme, VStack{Button{"Start", [&] { presses++; }}});
    frame(plain, {move(outside)});
    EXPECT_EQ(std::count(backend.pixels.begin(), backend.pixels.end(), theme.accent), 0);

    Widgets ui(*g, Corner::topLeft, theme, VStack{MainButton{"Start", [&] { presses++; }}});
    frame(ui, {move(outside)});
    EXPECT_GT(std::count(backend.pixels.begin(), backend.pixels.end(), theme.accent), 1000);
    click(ui, firstRow);
    EXPECT_EQ(presses, 1);
}

TEST_F(WidgetsTest, SeparatorGoesAcrossAColumnAndDownARow)
{
    Theme theme;
    theme.border = Color{255, 0, 255};
    auto longestLines = [&] { // across and down, inside the panel's own border
        std::pair<int, int> longest{0, 0};
        for (int y = 14; y < windowHeight; y++) {
            int across = 0;
            for (int x = 14; x < 200; x++) {
                across += backend.at(x, y) == theme.border;
            }
            longest.first = std::max(longest.first, across);
        }
        for (int x = 14; x < 200; x++) {
            int down = 0;
            for (int y = 14; y < 45; y++) {
                down += backend.at(x, y) == theme.border;
            }
            longest.second = std::max(longest.second, down);
        }
        return longest;
    };
    Widgets column(*g, Corner::topLeft, theme, VStack{Separator{}, Button{"A"}});
    frame(column, {move(outside)});
    EXPECT_GT(longestLines().first, 150);

    Widgets row(*g, Corner::topLeft, theme, VStack{HStack{Button{"A"}, Separator{}, Button{"B"}}, Label{"x"}});
    frame(row, {move(outside)});
    EXPECT_GT(longestLines().second, 20);
}

// A picture of 4 x 4 pixels, with red corners, blue edges and a green middle
class SkinTest : public WidgetsTest
{
protected:
    CanvasImageLoader loader{backend};
    std::string file;

    void SetUp() override
    {
        WidgetsTest::SetUp();
        file = (assets / "frame.png").string();
        Image image(loader, 4, 4, GREEN, true);
        for (int i = 0; i < 4; i++) {
            for (Vec2i32 p : {Vec2i32{i, 0}, Vec2i32{i, 3}, Vec2i32{0, i}, Vec2i32{3, i}}) {
                image.setPixel(p.x, p.y, i == 0 || i == 3 ? RED : BLUE);
            }
        }
        image.save(file);
    }

    void drawSkin(const Skin& skin, int width, int height, Skin::Look look = Skin::Look::normal)
    {
        canvas->beginFrame(windowWidth, windowHeight);
        skin.draw(*canvas, {10, 20}, width, height, look);
        canvas->endFrame();
    }
};

TEST_F(SkinTest, KeepsItsCornersAtAnySize)
{
    const Skin skin{loader, file, 1, 3};
    for (auto [width, height] : {std::pair{12, 12}, {50, 31}, {101, 7}}) {
        drawSkin(skin, width, height);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                const bool atSide = x < 3 || x >= width - 3;
                const bool atEnd = y < 3 || y >= height - 3;
                ASSERT_EQ(backend.at(10 + x, 20 + y), atSide && atEnd ? RED : atSide || atEnd ? BLUE : GREEN) << x << ", " << y;
            }
        }
        EXPECT_EQ(backend.numDrawn(), width * height);
    }
}

TEST_F(SkinTest, SmallerThanItsCornersIsOnlyCorners)
{
    const Skin skin{loader, file, 1, 10};
    drawSkin(skin, 9, 5);
    EXPECT_EQ(backend.numDrawn(), 45);
    EXPECT_EQ(std::count(backend.pixels.begin(), backend.pixels.end(), RED), 45);
}

TEST_F(SkinTest, IsLighterWhenHoveredAndDarkerWhenPressed)
{
    const Skin skin{loader, file, 1};
    drawSkin(skin, 10, 10, Skin::Look::hovered);
    EXPECT_GT(backend.at(15, 25).r, 0);
    drawSkin(skin, 10, 10, Skin::Look::pressed);
    EXPECT_LT(backend.at(15, 25).g, 255);
}

TEST_F(SkinTest, SaysWhatIsWrongWithTheSizes)
{
    EXPECT_THROW((Skin{loader, file, 2}), std::invalid_argument);
    EXPECT_THROW((Skin{loader, file, -1}), std::invalid_argument);
    EXPECT_THROW((Skin{loader, file, 1, 0}), std::invalid_argument);
}

TEST_F(SkinTest, WhatHasNoPictureKeepsItsPlainShape)
{
    Theme theme = Theme::dark();
    theme.panelSkin = Skin{loader, file, 1, 2};
    int presses = 0;
    Widgets ui(*g, Corner::topLeft, theme, VStack{MainButton{"Start", [&] { presses++; }}});
    frame(ui, {move(outside)});
    EXPECT_EQ(backend.at(10, 10), RED);
    EXPECT_EQ(backend.at(100, 10), BLUE);
    EXPECT_GT(std::count(backend.pixels.begin(), backend.pixels.end(), theme.accent), 1000);
    click(ui, firstRow);
    EXPECT_EQ(presses, 1);
}

TEST_F(SkinTest, BuiltInSkinsHaveTheirPictures)
{
    double speed = 5;
    bool sound = true;
    std::string name = "Al";
    for (const Theme& theme : {Theme::wood(loader), Theme::stone(loader), Theme::pixel(loader)}) {
        EXPECT_TRUE(theme.panelSkin && theme.buttonSkin && theme.mainButtonSkin && theme.textBoxSkin);
        Widgets ui(*g, Corner::topLeft, theme, VStack{Slider{"Speed", &speed, 0, 10}, CheckBox{"Sound", &sound}, TextBox{"Name", &name}, Button{"Restart"}});
        frame(ui);
        EXPECT_GT(backend.numDrawn(), 0);
    }
}

TEST(ThemeTest, HeadingIsLargerAndBold)
{
    Theme theme;
    EXPECT_GT(theme.headingFont().getSize(), theme.textSize);
    EXPECT_EQ(theme.headingFont().getFace(), FontFace::RobotoBold);
    theme.font = FontFace::Pixel;
    EXPECT_EQ(theme.headingFont().getFace(), FontFace::PixelBold);
    theme.font = FontFace::User1;
    EXPECT_EQ(theme.headingFont().getFace(), FontFace::User1);
}

TEST_F(WidgetsTest, ThemeCanChangeWhileTheProgramRuns)
{
    std::string name = "Al";
    Widgets ui(*g, Corner::topLeft, VStack{TextBox{"Name", &name}, Button{"Restart"}});
    frame(ui, {move(outside)});
    const auto dark = backend.pixels;

    Theme theme = Theme::arcade();
    theme.textSize = 30;
    ui.setTheme(theme);
    frame(ui);
    EXPECT_FALSE(backend.pixels == dark);

    Widgets same(*g, Corner::topLeft, theme, VStack{TextBox{"Name", &name}, Button{"Restart"}});
    const auto changed = backend.pixels;
    frame(same);
    EXPECT_TRUE(backend.pixels == changed);

    ui.setTheme(Theme::dark());
    frame(ui);
    EXPECT_TRUE(backend.pixels == dark);
}

// The size of what was drawn, from the top left corner of the window
std::pair<int, int> drawnSize(const SoftwareBackend& backend, Color color)
{
    std::pair<int, int> size{0, 0};
    for (int y = 0; y < windowHeight; y++) {
        for (int x = 0; x < windowWidth; x++) {
            if (backend.at(x, y) == color) {
                size = {std::max(size.first, x + 1), std::max(size.second, y + 1)};
            }
        }
    }
    return size;
}

TEST_F(WidgetsTest, ScaleChangesTheSizeOfEveryWidget)
{
    double speed = 5;
    bool sound = true;
    std::string name = "Al";
    Theme theme;
    theme.border = Color{255, 0, 255};
    theme.corners = 0;
    const std::vector<LayoutHelper::Wrapper> widgets{
        Label{"Score", &speed}, Slider{"Speed", &speed, 0, 10}, CheckBox{"Sound", &sound}, TextBox{"Name", &name},
        Button{"Restart"}, MainButton{"Start"}, Heading{"Settings"}, HStack{Button{"A"}, Button{"B"}},
        VStack{Button{"A"}, Separator{}, Button{"B"}}};
    for (size_t i = 0; i < widgets.size(); i++) {
        Widgets ui(*g, Corner::topLeft, theme, widgets[i]);
        frame(ui, {move(outside)});
        const auto [width, height] = drawnSize(backend, theme.border);
        ui.setScale(1.5);
        frame(ui);
        const auto [scaledWidth, scaledHeight] = drawnSize(backend, theme.border);
        EXPECT_NEAR(scaledWidth, 1.5 * width, 3) << i;
        EXPECT_NEAR(scaledHeight, 1.5 * height, 4) << i;
    }
}

TEST_F(WidgetsTest, ScaleCanChangeWhileTheProgramRuns)
{
    std::string name = "Al";
    double speed = 5;
    Widgets ui(*g, Corner::topLeft, VStack{TextBox{"Name", &name}, Slider{"Speed", &speed, 0, 10}, Button{"Restart"}});
    frame(ui, {move(outside)});
    const auto normal = backend.pixels;

    ui.setScale(1.3);
    EXPECT_EQ(ui.getScale(), 1.3);
    frame(ui);
    const auto large = backend.pixels;
    EXPECT_FALSE(large == normal);

    // A new theme keeps the scale, and the program gets back the theme that it chose
    ui.setTheme(Theme::light());
    EXPECT_EQ(ui.getTheme().textSize, Theme::light().textSize);
    ui.setTheme(Theme::dark());
    frame(ui);
    EXPECT_TRUE(backend.pixels == large);

    ui.setScale(1);
    frame(ui);
    EXPECT_TRUE(backend.pixels == normal);
}

TEST_F(WidgetsTest, ScaleHasToBeMoreThanZero)
{
    Widgets ui(*g, Corner::topLeft, VStack{Button{"Restart"}});
    EXPECT_THROW(ui.setScale(0), std::invalid_argument);
    EXPECT_THROW(ui.setScale(-1), std::invalid_argument);
    EXPECT_THROW(ui.setScale(std::nan("")), std::invalid_argument);
    ui.setScale(0.01);
    frame(ui);
}

TEST_F(WidgetsTest, WidgetsWorkWhereTheyAreDrawnWhenScaled)
{
    int presses = 0;
    Widgets ui(*g, Corner::topLeft, VStack{Label{"x"}, Button{"Restart", [&] { presses++; }}});
    frame(ui);
    const Vec2d lowerInScaledButton{200, 115};
    click(ui, lowerInScaledButton);
    EXPECT_EQ(presses, 0);
    ui.setScale(2);
    frame(ui);
    click(ui, lowerInScaledButton);
    EXPECT_EQ(presses, 1);
    EXPECT_TRUE(ui.usesMouse());
}

TEST_F(WidgetsTest, SliderCanSetTheScaleOfItsOwnPanel)
{
    double size = 1;
    Widgets ui(*g, Corner::topLeft, VStack{Slider{"Size", &size, 0.5, 2}});
    frame(ui);
    frame(ui, {press(belowCaption)});
    frame(ui, {drag(belowCaption + Vec2d{60, 0})});
    const double chosen = size;
    EXPECT_GT(chosen, 1.3);
    EXPECT_LT(chosen, 1.9);
    for (int i = 1; i <= 5; i++) { // the mouse stays there, and the slider doesn't tremble
        ui.setScale(size);
        frame(ui, {drag(belowCaption + Vec2d{60, 0})});
        EXPECT_DOUBLE_EQ(size, chosen);
    }
}

TEST_F(SkinTest, ScaledPixelsStaySquare)
{
    const Skin skin{loader, file, 1, 2};
    for (auto [scale, pixelSize] : {std::pair{0.1, 1}, {1.0, 2}, {1.2, 2}, {1.5, 3}, {2.0, 4}}) {
        const Skin scaled = skin.scaled(scale);
        EXPECT_EQ(scaled.cornerSize(), pixelSize);
        drawSkin(scaled, 40, 30);
        const auto pixels = backend.pixels;
        drawSkin(Skin{loader, file, 1, pixelSize}, 40, 30);
        EXPECT_TRUE(backend.pixels == pixels) << scale;
    }
    EXPECT_FALSE(Skin{}.scaled(2));
}

TEST(ThemeTest, TextCanBeReadOnTheAccentColor)
{
    Theme theme;
    theme.accent = YELLOW;
    EXPECT_EQ(theme.textOnAccent(), BLACK);
    theme.accent = BLUE;
    EXPECT_EQ(theme.textOnAccent(), WHITE);
}

TEST(ShowValue, IsShort)
{
    EXPECT_EQ(LayoutHelper::showValue(0.1 + 0.2), "0.3");
    EXPECT_EQ(LayoutHelper::showValue(5.0), "5");
    EXPECT_EQ(LayoutHelper::showValue(100.0), "100");
    EXPECT_EQ(LayoutHelper::showValue(-0.001), "0");
    EXPECT_EQ(LayoutHelper::showValue(2.5f), "2.5");
    EXPECT_EQ(LayoutHelper::showValue(12), "12");
    EXPECT_EQ(LayoutHelper::showValue(true), "yes");
    EXPECT_EQ(LayoutHelper::showValue(std::string{"Al"}), "Al");
}

} // namespace

class SettingsPanelTest : public WidgetsTest
{
protected:
    std::string file = (fs::temp_directory_path() / "mssm_settings_panel_test.txt").string();

    void SetUp() override
    {
        fs::remove(file);
        WidgetsTest::SetUp();
    }
    void TearDown() override
    {
        WidgetsTest::TearDown();
        fs::remove(file);
    }

    void frame(SettingsPanel& panel, std::vector<Event> events = {})
    {
        startFrame(std::move(events));
        panel.draw();
        canvas->endFrame();
    }
    void click(SettingsPanel& panel, Vec2d pos)
    {
        frame(panel, {press(pos)});
        frame(panel, {release(pos)});
    }

    // Clicks down the panel until something changes
    template <typename CHANGED>
    bool clickUntil(SettingsPanel& panel, int x, CHANGED changed)
    {
        for (int y = 20; y < windowHeight && !changed(); y += 8) {
            click(panel, {double(x), double(y)});
        }
        return changed();
    }
};

TEST_F(SettingsPanelTest, KeyOpensAndClosesIt)
{
    SettingsPanel panel(*g, {}, file);
    frame(panel);
    EXPECT_FALSE(panel.isOpen());
    frame(panel, {key(Key::F10)});
    EXPECT_TRUE(panel.isOpen());
    EXPECT_TRUE(window.isInputMuted());
    frame(panel, {key(Key::F10)});
    EXPECT_FALSE(panel.isOpen());
    EXPECT_FALSE(window.isInputMuted());

    panel.setKey(Key::F9);
    frame(panel, {key(Key::F10)});
    EXPECT_FALSE(panel.isOpen());
    frame(panel, {key(Key::F9)});
    EXPECT_TRUE(panel.isOpen());
    frame(panel, {key(Key::ESC)});
    EXPECT_FALSE(panel.isOpen());
}

TEST_F(SettingsPanelTest, InputComesBackWhenThePanelIsGone)
{
    {
        SettingsPanel panel(*g, {}, file);
        panel.setOpen(true);
        EXPECT_TRUE(window.isInputMuted());
    }
    EXPECT_FALSE(window.isInputMuted());
}

TEST_F(SettingsPanelTest, ChoicesAreSavedForTheNextTime)
{
    const auto vsyncIsOff = [&] { return !window.settings().vsync; };
    {
        SettingsPanel panel(*g, {}, file);
        frame(panel);
        EXPECT_FALSE(clickUntil(panel, 120, vsyncIsOff)); // it's closed
        EXPECT_FALSE(fs::exists(file));
        panel.setOpen(true);
        frame(panel);
        EXPECT_TRUE(clickUntil(panel, 120, vsyncIsOff));
        frame(panel);
    }
    window.settings() = {};
    SettingsPanel panel(*g, {}, file);
    EXPECT_FALSE(window.settings().vsync);
    EXPECT_FALSE(window.settings().fullScreen);
}

TEST_F(SettingsPanelTest, DefaultsAreWhatTheProgramChose)
{
    window.settings().fullScreen = true;
    GraphicsSettings{.vsync = false, .fullScreen = false}.save(file);
    SettingsPanel panel(*g, {}, file);
    EXPECT_FALSE(window.settings().vsync);
    EXPECT_FALSE(window.settings().fullScreen);

    panel.setOpen(true);
    frame(panel);
    // From the bottom, so that this gets to the button before the check boxes
    for (int y = windowHeight - 10; y > 0 && !window.settings().vsync; y -= 8) {
        click(panel, {60, double(y)});
    }
    EXPECT_TRUE(window.settings().vsync);
    EXPECT_TRUE(window.settings().fullScreen);
}

TEST_F(SettingsPanelTest, ShowsWhatWorksInTheProgram)
{
    // Clicks everywhere, except on the last row with the buttons, and returns what has changed
    auto clickEverywhere = [&](auto& graphics, int lastY) {
        window.settings() = {};
        SettingsPanel panel(graphics, {}, file);
        panel.setOpen(true);
        frame(panel);
        bool smoothChanged = false;
        bool shadowsChanged = false;
        bool farDetailChanged = false;
        bool glowChanged = false;
        bool cornersChanged = false;
        bool detailChanged = false;
        for (int y = 20; y < lastY; y += 8) {
            for (int x = 40; x < windowWidth - 15; x += 25) {
                click(panel, {double(x), double(y)});
                window.settings().uiSize = 1; // so the rows stay where they are
                smoothChanged |= !window.settings().smoothEdges;
                shadowsChanged |= window.settings().shadows != ShadowQuality::High;
                farDetailChanged |= window.settings().farDetail != FarDetail::Normal;
                glowChanged |= !window.settings().glow;
                cornersChanged |= !window.settings().ambientOcclusion;
                detailChanged |= window.settings().showDetail;
            }
        }
        fs::remove(file);
        return std::tuple{smoothChanged, shadowsChanged, farDetailChanged, glowChanged, cornersChanged, detailChanged};
    };
    TestGraphics3d g3d(window, *canvas);
    EXPECT_EQ(clickEverywhere(*g, 155), (std::tuple{false, false, false, false, false, false}));
    window.hasQuality = true;
    EXPECT_EQ(clickEverywhere(*g, 222), (std::tuple{true, false, false, false, false, false}));
    EXPECT_EQ(clickEverywhere(g3d, 377), (std::tuple{true, true, true, true, true, true}));
}

TEST_F(WidgetsTest, UiSizeSettingChangesEveryPanel)
{
    Theme theme;
    theme.border = Color{255, 0, 255};
    theme.corners = 0;
    Widgets ui(*g, Corner::topLeft, theme, VStack{Button{"Restart"}});
    ui.setScale(1.2);
    frame(ui);
    const auto [width, height] = drawnSize(backend, theme.border);
    window.settings().uiSize = 1.5;
    frame(ui);
    const auto [largeWidth, largeHeight] = drawnSize(backend, theme.border);
    EXPECT_NEAR(largeWidth, 1.5 * width, 3);
    EXPECT_NEAR(largeHeight, 1.5 * height, 4);
    EXPECT_EQ(ui.getScale(), 1.2); // what the program chose

    ui.setScale(1.2); // a program can do this in every frame
    frame(ui);
    EXPECT_EQ(drawnSize(backend, theme.border), (std::pair{largeWidth, largeHeight}));
}

TEST_F(SettingsPanelTest, UiSizeCanBeChosenAndIsSaved)
{
    SettingsPanel panel(*g, {}, file);
    panel.setOpen(true);
    frame(panel);
    std::set<double> chosen;
    for (int x = 80; x < windowWidth - 15; x += 10) {
        window.settings().uiSize = 1;
        frame(panel);
        click(panel, {double(x), 135});
        chosen.insert(window.settings().uiSize);
        GraphicsSettings loaded;
        loaded.load(file);
        EXPECT_EQ(loaded.uiSize, window.settings().uiSize);
    }
    EXPECT_EQ(chosen, (std::set{0.75, 1.0, 1.25, 1.5, 2.0}));
}
