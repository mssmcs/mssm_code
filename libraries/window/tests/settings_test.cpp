#include "mutedevents.h"
#include "testwindow.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

using namespace mssm;

class SettingsTest : public ::testing::Test
{
protected:
    // Tests can run at the same time, so each has a file of its own
    std::string file = (std::filesystem::temp_directory_path()
                        / (std::string{"mssm_settings_test_"} + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".txt")).string();

    void SetUp() override { std::filesystem::remove(file); }
    void TearDown() override { std::filesystem::remove(file); }
};

TEST_F(SettingsTest, FileKeepsEverySetting)
{
    for (ShadowQuality shadows : {ShadowQuality::Off, ShadowQuality::Low, ShadowQuality::High}) {
        const FarDetail farDetail = shadows == ShadowQuality::Off ? FarDetail::Normal : shadows == ShadowQuality::Low ? FarDetail::Low : FarDetail::High;
        const GraphicsSettings changed{.vsync = false, .fullScreen = true, .uiSize = 1.25, .shadows = shadows, .smoothEdges = false, .glow = false, .ambientOcclusion = false, .farDetail = farDetail, .showFrameTimes = true, .showDetail = true};
        EXPECT_TRUE(changed.save(file));
        GraphicsSettings loaded;
        loaded.load(file);
        EXPECT_EQ(loaded, changed);
    }
}

TEST_F(SettingsTest, WhatTheFileDoesNotSayStays)
{
    GraphicsSettings settings{.vsync = false, .fullScreen = true};
    settings.load(file); // there is none
    EXPECT_EQ(settings, (GraphicsSettings{.vsync = false, .fullScreen = true}));

    std::ofstream(file) << "something = on\n\nvsync = maybe\nfullScreen = off\nvsync on\nshadows = on\nuiSize = 0\nuiSize = big\nuiSize = 1000\nuiSize = nan\n";
    settings.load(file);
    EXPECT_EQ(settings, (GraphicsSettings{.vsync = false, .fullScreen = false}));
}

TEST_F(SettingsTest, SavingWhereItCannotSaysSo)
{
    EXPECT_FALSE(GraphicsSettings{}.save(file + "/not/a/folder"));
}

TEST_F(SettingsTest, WindowOnlyHearsAboutChanges)
{
    TestWindow window;
    window.nextFrame();
    window.nextFrame();
    EXPECT_TRUE(window.vsyncChanges.empty());
    EXPECT_EQ(window.fullScreenChanges, 0);

    window.settings() = {.vsync = false, .fullScreen = true};
    window.nextFrame();
    window.nextFrame();
    EXPECT_EQ(window.vsyncChanges, std::vector<bool>{false});
    EXPECT_EQ(window.fullScreenChanges, 1);
}

TEST_F(SettingsTest, EnvironmentVariableWins)
{
#ifdef _WIN32
    GTEST_SKIP() << "no setenv";
#else
    setenv("MSSM_VSYNC", "0", 1);
    TestWindow window;
    unsetenv("MSSM_VSYNC");
    EXPECT_TRUE(window.isVsyncForced());
    window.nextFrame();
    window.settings().vsync = false;
    window.nextFrame();
    window.settings().vsync = true;
    window.nextFrame();
    EXPECT_EQ(window.vsyncChanges, std::vector<bool>{false});
#endif
}

TEST_F(SettingsTest, MouseIsNotCapturedWhileInputIsMuted)
{
    TestWindow window;
    window.captureMouse(true);
    window.nextFrame();
    EXPECT_TRUE(window.isMouseCaptured());
    window.muteInput(true);
    window.nextFrame();
    EXPECT_FALSE(window.isMouseCaptured());
    window.muteInput(false);
    window.nextFrame();
    EXPECT_TRUE(window.isMouseCaptured());
}

TEST_F(SettingsTest, MutedEventsOnlyHaveReleasedKeys)
{
    TestWindow  window;
    MutedEvents muted(&window);
    window.nextFrame();
    window.press(Key::Space);
    window.postEvent(5, 5, EvtType::MousePress, ModKey::None, MouseButton::Left);
    window.postEvent(0, 0, EvtType::TextInput, ModKey::None, 'x');
    window.postEvent(0, 0, EvtType::KeyRelease, ModKey::None, 'W');
    muted.update();

    EXPECT_FALSE(muted.onKeyPress(Key::Space));
    EXPECT_FALSE(muted.isKeyPressed(Key::Space));
    EXPECT_FALSE(muted.onMousePress(MouseButton{MouseButton::Left}));
    EXPECT_FALSE(muted.isMousePressed(MouseButton{MouseButton::Left}));
    EXPECT_EQ(muted.getKeyPressed(), Key::None);
    EXPECT_TRUE(muted.onKeyRelease('W'));
    ASSERT_EQ(muted.events().size(), 1);
    EXPECT_EQ(muted.events()[0].evtType, EvtType::KeyRelease);
}
