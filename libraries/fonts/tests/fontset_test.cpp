#include "fontset.h"
#include "paths.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>

namespace fs = std::filesystem;

// Each test puts empty stand-in font files in an assets folder beside this program,
// which is where a real app's fonts are copied.
class FontSetTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";

    void SetUp() override { fs::remove_all(assets); fs::create_directories(assets / "fonts"); }
    void TearDown() override { fs::remove_all(assets); }

    void addFile(const std::string& name) { std::ofstream(assets / name) << "x"; }

    // Hands out ids in load order, as fontstash does
    std::map<std::string, int> loaded;
    FontSet load()
    {
        FontSet fonts;
        fonts.load([this](const std::string&, const std::string& path) {
            int id = static_cast<int>(loaded.size());
            loaded[fs::path(path).filename().string()] = id;
            return id;
        });
        return fonts;
    }
};

TEST_F(FontSetTest, EachFaceGetsItsOwnFile)
{
    addFile("fonts/Roboto-Regular.ttf");
    addFile("fonts/Roboto-Bold.ttf");
    addFile("fonts/Roboto-Light.ttf");
    addFile("fonts/PixelifySans-Regular.ttf");
    addFile("fonts/PixelifySans-Bold.ttf");
    FontSet fonts = load();
    EXPECT_EQ(fonts.id(FontInfo::Normal(20)), loaded.at("Roboto-Regular.ttf"));
    EXPECT_EQ(fonts.id(FontInfo::Bold(20)), loaded.at("Roboto-Bold.ttf"));
    EXPECT_EQ(fonts.id(FontInfo::Light(20)), loaded.at("Roboto-Light.ttf"));
    EXPECT_EQ(fonts.id(FontFace::Pixel), loaded.at("PixelifySans-Regular.ttf"));
    EXPECT_EQ(fonts.id(FontFace::PixelBold), loaded.at("PixelifySans-Bold.ttf"));
}

TEST_F(FontSetTest, AppsOwnCopyWins)
{
    addFile("fonts/Roboto-Bold.ttf");
    EXPECT_TRUE(fs::equivalent(FontSet::findFile(FontFace::RobotoBold), assets / "fonts/Roboto-Bold.ttf"));
    addFile("Roboto-Bold.ttf");
    EXPECT_TRUE(fs::equivalent(FontSet::findFile(FontFace::RobotoBold), assets / "Roboto-Bold.ttf"));
}

TEST_F(FontSetTest, MissingFaceFallsBackToRegular)
{
    addFile("fonts/Roboto-Regular.ttf");
    addFile("fonts/Roboto-Light.ttf");
    FontSet fonts = load();
    EXPECT_EQ(fonts.id(FontFace::RobotoBold), loaded.at("Roboto-Regular.ttf"));
    EXPECT_EQ(fonts.id(FontFace::RobotoLight), loaded.at("Roboto-Light.ttf"));
}

TEST_F(FontSetTest, MissingRegularDoesNotShiftTheOthers)
{
    addFile("fonts/Roboto-Bold.ttf");
    addFile("fonts/Roboto-Light.ttf");
    FontSet fonts = load();
    EXPECT_EQ(fonts.id(FontFace::RobotoBold), loaded.at("Roboto-Bold.ttf"));
    EXPECT_EQ(fonts.id(FontFace::RobotoLight), loaded.at("Roboto-Light.ttf"));
}

TEST_F(FontSetTest, NoFontsGivesMinusOne)
{
    FontSet fonts = load();
    EXPECT_EQ(fonts.id(FontFace::Roboto), -1);
    EXPECT_EQ(fonts.id(FontFace::RobotoBold), -1);
}

TEST_F(FontSetTest, UserFacesFollowTheBuiltInOnes)
{
    FontSet fonts;
    EXPECT_EQ(fonts.id(FontFace::User1), FontSet::NumBuiltIn);
}
