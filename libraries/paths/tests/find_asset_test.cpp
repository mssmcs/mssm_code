#include "paths.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

namespace fs = std::filesystem;

class FindAssetTest : public ::testing::Test
{
protected:
    fs::path root = fs::path(Paths::executablePath()).parent_path() / "find_asset_test";

    void SetUp() override { fs::remove_all(root); }
    void TearDown() override { fs::remove_all(root); }

    void addFile(const fs::path& name)
    {
        fs::create_directories((root / name).parent_path());
        std::ofstream(root / name) << "x";
    }

    std::string find(const fs::path& exe, const std::string& asset)
    {
        fs::create_directories((root / exe).parent_path());
        return Paths::findAssetFor((root / exe).string(), asset);
    }
};

TEST_F(FindAssetTest, BesideTheProgram)
{
    addFile("assets/a.txt");
    EXPECT_TRUE(fs::equivalent(find("app", "a.txt"), root / "assets/a.txt"));
}

TEST_F(FindAssetTest, InstalledAppFindsAssetsBesideBin)
{
    addFile("assets/a.txt");
    EXPECT_TRUE(fs::equivalent(find("bin/app", "a.txt"), root / "assets/a.txt"));
}

// An installed Vulkan app has its compiled shaders in bin/assets and the rest in assets
TEST_F(FindAssetTest, InstalledAppSearchesBothFolders)
{
    addFile("bin/assets/vulkan/s.spv");
    addFile("assets/a.txt");
    EXPECT_TRUE(fs::equivalent(find("bin/app", "a.txt"), root / "assets/a.txt"));
    EXPECT_TRUE(fs::equivalent(find("bin/app", "vulkan\\s.spv"), root / "bin/assets/vulkan/s.spv"));
}

TEST_F(FindAssetTest, NearestFolderWins)
{
    addFile("bin/assets/a.txt");
    addFile("assets/a.txt");
    EXPECT_TRUE(fs::equivalent(find("bin/app", "a.txt"), root / "bin/assets/a.txt"));
}

TEST_F(FindAssetTest, MacBundleUsesResources)
{
    addFile("My.app/Contents/Resources/fonts/a.ttf");
    EXPECT_TRUE(fs::equivalent(find("My.app/Contents/MacOS/app", "fonts/a.ttf"),
                               root / "My.app/Contents/Resources/fonts/a.ttf"));
}

TEST_F(FindAssetTest, MissingFileReturnsTheNameItWasGiven)
{
    addFile("assets/a.txt");
    EXPECT_EQ(find("bin/app", "missing.txt"), "missing.txt");
}
