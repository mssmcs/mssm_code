#include "textrenderer.h"
#include "paths.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <vector>

namespace fs = std::filesystem;

// A back end that only records what it is asked to do
class TextRendererTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
    }
    void TearDown() override { fs::remove_all(assets); }

    std::vector<unsigned char> texture = std::vector<unsigned char>(TextRenderer::AtlasSize * TextRenderer::AtlasSize);
    bool updatesInside{true};
    int numVertices{0};
    float maxX{-1e9f}, minY{1e9f}, maxY{-1e9f};
    mssm::Color drawnColor;

    TextRenderer makeRenderer()
    {
        return TextRenderer(
            [this](int x, int y, int w, int h, const unsigned char* atlas) {
                const int size = TextRenderer::AtlasSize;
                if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > size || y + h > size) {
                    updatesInside = false;
                    return;
                }
                for (int row = y; row < y + h; row++) {
                    std::copy_n(atlas + row * size + x, w, texture.begin() + row * size + x);
                }
            },
            [this](const float* positions, const float*, int count, mssm::Color color) {
                numVertices += count;
                drawnColor = color;
                for (int i = 0; i < count; i++) {
                    maxX = std::max(maxX, positions[i * 2]);
                    minY = std::min(minY, positions[i * 2 + 1]);
                    maxY = std::max(maxY, positions[i * 2 + 1]);
                }
            });
    }

    static TextExtents measure(TextRenderer& text, const FontInfo& font, const std::string& str)
    {
        TextExtents extents;
        text.textExtents(font, str, extents);
        return extents;
    }
};

TEST_F(TextRendererTest, DrawsTwoTrianglesPerCharacter)
{
    TextRenderer text = makeRenderer();
    text.draw(10, 20, 30, "Hello", mssm::RED);
    EXPECT_EQ(numVertices, 5 * 6);
    EXPECT_EQ(drawnColor.toUIntARGB(), mssm::RED.toUIntARGB());
    EXPECT_TRUE(std::any_of(texture.begin(), texture.end(), [](unsigned char c) { return c > 0; }));
}

TEST_F(TextRendererTest, MeasuresTheFaceItDraws)
{
    TextRenderer text = makeRenderer();
    const std::string str = "Hamburg";
    EXPECT_NE(text.textWidth(FontInfo::Normal(48), str), text.textWidth(FontInfo::Bold(48), str));

    for (const FontInfo& font : {FontInfo::Normal(48), FontInfo::Bold(48), FontInfo::Light(48)}) {
        maxX = -1e9f;
        text.draw(100, 100, font, str);
        // the width is measured from the starting point, not the first character's edge
        EXPECT_NEAR(maxX - 100, text.textWidth(font, str), 2);
    }
}

// The size is the height of the font's em square, as in NanoVG. In Roboto a capital is
// 1456 units tall out of 2048.
TEST_F(TextRendererTest, SizeIsTheEmSize)
{
    TextRenderer text = makeRenderer();
    text.draw(0, 0, 200, "H");
    EXPECT_NEAR(maxY - minY, 200 * 1456.0 / 2048, 4);
    EXPECT_NEAR(measure(text, 200, "H").fontHeight, 200, 1);
    EXPECT_NEAR(measure(text, 200, "H").textHeight, 200, 1);
}

TEST_F(TextRendererTest, CharacterOffsetsMatchTheAdvance)
{
    TextRenderer text = makeRenderer();
    const std::string str = "a b c";
    const auto offsets = text.getCharacterXOffsets(20, 50, str);
    ASSERT_EQ(offsets.size(), str.size() + 1);
    EXPECT_EQ(offsets.front(), 50);
    EXPECT_TRUE(std::is_sorted(offsets.begin(), offsets.end()));
    EXPECT_NEAR(offsets.back() - 50, measure(text, 20, str).textAdvance, 1);

    EXPECT_EQ(text.getCharacterXOffsets(20, 50, ""), std::vector<double>{50});
}

TEST_F(TextRendererTest, KeepsDrawingWhenTheAtlasFills)
{
    TextRenderer text = makeRenderer();
    std::string str;
    for (char c = '!'; c <= '~'; c++) {
        str += c;
    }
    for (int size = 60; size < 160; size += 4) {
        numVertices = 0;
        text.draw(0, 0, size, str);
        EXPECT_EQ(numVertices, static_cast<int>(str.size()) * 6) << "size " << size;
    }
    EXPECT_TRUE(updatesInside);
}

TEST_F(TextRendererTest, NoFontsDrawsNothing)
{
    fs::remove_all(assets / "fonts");
    TextRenderer text = makeRenderer();
    text.draw(0, 0, 20, "Hello");
    EXPECT_EQ(numVertices, 0);
    EXPECT_EQ(measure(text, 20, "Hello").textWidth, 0);
    EXPECT_EQ(text.getCharacterXOffsets(20, 5, "Hello"), std::vector<double>{5});
}
