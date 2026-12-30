#include <cmath>
#include <cstring>
#include <filesystem>
#include <gtest/gtest.h>
#include <utility>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "softwarebackend.h"
#include "stb_image_write.h"

using namespace mssm;
namespace fs = std::filesystem;

class CanvasImageLoaderTest : public ::testing::Test
{
protected:
    SoftwareBackend backend;
    CanvasImageLoader loader{backend};
    fs::path file = fs::temp_directory_path() / "canvasimageloader_test.png";

    void TearDown() override
    {
        fs::remove(file);
        EXPECT_TRUE(backend.textures.empty()) << "a texture was not destroyed";
    }

    // A pixel of the image's texture
    Color textureAt(const Image& image, int x, int y)
    {
        auto& texture = backend.textures.at(image.textureIndex());
        auto* p = &texture.pixels[(y * texture.width + x) * 4];
        return {p[0], p[1], p[2], p[3]};
    }
};

TEST_F(CanvasImageLoaderTest, CreatesSharpImageOfOneColor)
{
    Image image(loader, 3, 2, ORANGE);
    EXPECT_EQ(image.width(), 3);
    EXPECT_EQ(image.height(), 2);
    EXPECT_EQ(textureAt(image, 2, 1), ORANGE);
    EXPECT_EQ(backend.textures.at(image.textureIndex()).filter, TextureFilter::Sharp);
    EXPECT_EQ(image.pixels(), nullptr);
}

TEST_F(CanvasImageLoaderTest, ChangedPixelsShowAfterUpdatePixels)
{
    Image image(loader, 3, 2, BLACK, true);
    image.setPixel(2, 1, RED);
    EXPECT_EQ(image.getPixel(2, 1), RED);
    EXPECT_EQ(textureAt(image, 2, 1), BLACK);
    image.updatePixels();
    EXPECT_EQ(textureAt(image, 2, 1), RED);
    EXPECT_EQ(textureAt(image, 1, 1), BLACK);
}

TEST_F(CanvasImageLoaderTest, SavesAndLoadsSmoothImageWithSeeThroughPixels)
{
    Image image(loader, 3, 2, GREEN, true);
    image.setPixel(0, 1, Color(200, 100, 50, 128));
    image.save(file.string());

    Image loaded(loader, file.string(), true);
    EXPECT_EQ(loaded.width(), 3);
    EXPECT_EQ(loaded.height(), 2);
    EXPECT_EQ(loaded.getPixel(0, 1), Color(200, 100, 50, 128));
    EXPECT_EQ(textureAt(loaded, 0, 1), Color(200, 100, 50, 128));
    EXPECT_EQ(textureAt(loaded, 0, 0), GREEN);
    EXPECT_EQ(backend.textures.at(loaded.textureIndex()).filter, TextureFilter::Smooth);
}

TEST_F(CanvasImageLoaderTest, LoadsPixelArtSharp)
{
    Image(loader, 3, 2, GREEN, true).save(file.string());

    Image smooth(loader, file.string());
    Image pixelArt(loader, file.string(), ImageStyle::pixelArt);
    EXPECT_EQ(backend.textures.at(smooth.textureIndex()).filter, TextureFilter::Smooth);
    EXPECT_EQ(backend.textures.at(pixelArt.textureIndex()).filter, TextureFilter::Sharp);
}

TEST_F(CanvasImageLoaderTest, MakesImageFromPixels)
{
    Image image(loader);
    image.img = loader.initImg(2, 1, new Color[2]{RED, BLUE}, true);
    EXPECT_EQ(textureAt(image, 0, 0), RED);
    EXPECT_EQ(textureAt(image, 1, 0), BLUE);
    EXPECT_EQ(image.getPixel(1, 0), BLUE);
}

TEST_F(CanvasImageLoaderTest, CopiesShareOneTexture)
{
    std::optional<Image> image{std::in_place, loader, 2, 2, RED};
    Image copy = *image;
    image.reset();
    EXPECT_EQ(textureAt(copy, 0, 0), RED);
    copy.set(4, 4, BLUE);
    EXPECT_EQ(backend.textures.size(), 1);
}

TEST_F(CanvasImageLoaderTest, SaysWhatWentWrong)
{
    EXPECT_THROW(Image(loader, "no such file.png"), std::runtime_error);
    EXPECT_THROW(Image(loader, 0, 5, RED), std::runtime_error);
    Image image(loader, 2, 2, RED);
    EXPECT_THROW(image.updatePixels(), std::runtime_error);
    EXPECT_THROW(image.save(file.string()), std::runtime_error);
}

TEST(CanvasLoaderTest, ImagesAndMeshesCanOutliveTheBackEnd)
{
    auto              backend = std::make_unique<SoftwareBackend>();
    CanvasImageLoader images(*backend);
    CanvasMeshLoader  meshes(*backend);

    TriangularMesh<Vertex3dUV> triangle;
    triangle.vertices.resize(3);
    triangle.indices = {0, 1, 2};
    std::optional<Image>      image{std::in_place, images, 2, 2, RED, true};
    std::optional<StaticMesh> mesh{std::in_place, meshes, triangle, *image};

    backend.reset();
    image->updatePixels(); // does nothing
    EXPECT_EQ(image->getPixel(1, 1), RED);
    mesh.reset();
    image.reset();
}

TEST_F(CanvasImageLoaderTest, MakesAnImageFromPixels)
{
    const std::vector<Color> pixels{RED, GREEN, BLUE, WHITE, BLACK, ORANGE};
    Image smooth(loader, 3, 2, pixels, true);
    EXPECT_EQ(textureAt(smooth, 1, 0), GREEN);
    EXPECT_EQ(textureAt(smooth, 2, 1), ORANGE);
    EXPECT_EQ(smooth.getPixel(0, 1), WHITE);
    EXPECT_EQ(backend.textures.at(smooth.textureIndex()).filter, TextureFilter::Smooth);

    Image sharp(loader, 3, 2, pixels, false, ImageStyle::pixelArt);
    EXPECT_EQ(backend.textures.at(sharp.textureIndex()).filter, TextureFilter::Sharp);
    EXPECT_EQ(sharp.pixels(), nullptr);

    EXPECT_THROW(Image(loader, 2, 2, pixels), std::runtime_error);
    EXPECT_THROW(Image(loader, -3, -2, pixels), std::runtime_error);
}

// --------------------------------------------------------- brighter than white

namespace {

void expectColor(BrightPixel pixel, float r, float g, float b, float tolerance)
{
    auto color = fromBrightPixel(pixel);
    EXPECT_NEAR(color[0], r, tolerance);
    EXPECT_NEAR(color[1], g, tolerance);
    EXPECT_NEAR(color[2], b, tolerance);
}

} // namespace

TEST(BrightPixelTest, KeepsColorsOfAnyBrightness)
{
    // Half of the smallest step, which depends on the brightest part
    for (float brightness : {0.001f, 0.3f, 0.5f, 0.9989f, 0.9999f, 1.0f, 1.9999f, 2.0f, 77.7f, 5000.0f, 65000.0f}) {
        SCOPED_TRACE(brightness);
        expectColor(toBrightPixel(brightness, brightness / 3, 0), brightness, brightness / 3, 0, brightness / 510);
        expectColor(toBrightPixel(0, brightness / 7, brightness), 0, brightness / 7, brightness, brightness / 510);
    }
    // How graphics cards read it: each part times 2 to the power of the exponent - 24
    EXPECT_EQ(toBrightPixel(1, 0.5f, 0), 256u | 128u << 9 | 16u << 27);
}

TEST(BrightPixelTest, HasLimits)
{
    expectColor(toBrightPixel(0, 0, 0), 0, 0, 0, 0);
    expectColor(toBrightPixel(1e9f, INFINITY, 1), MaxBright, MaxBright, 0, 0);
    expectColor(toBrightPixel(-1, NAN, 1), 0, 0, 1, 0);
    expectColor(toBrightPixel(1e-9f, 0, 0), 0, 0, 0, 0);
}

class BrightImageTest : public CanvasImageLoaderTest
{
protected:
    void SetUp() override { file.replace_extension(".hdr"); }

    // How much light there is, so 1 is white and 0.2 a medium gray
    void write(int width, int height, const std::vector<float>& values)
    {
        ASSERT_TRUE(stbi_write_hdr(file.string().c_str(), width, height, 3, values.data()));
    }

    static BrightPixel pixelOf(const std::vector<unsigned char>& bytes, size_t index)
    {
        BrightPixel pixel{};
        std::memcpy(&pixel, &bytes.at(index * 4), 4);
        return pixel;
    }
};

TEST_F(BrightImageTest, KeepsWhatIsBrighterThanWhiteAndItsAverages)
{
    // Black, white, 2 and 3 times as bright on the screen, and then the same for red and blue
    const float two = std::pow(2.0f, 2.2f);
    const float three = std::pow(3.0f, 2.2f);
    write(4, 2, {0, 0, 0, 1, 1, 1, two, two, two, three, three, three, 0, 0, 0, 1, 0, 0, two, 0, 0, 0, 0, three});
    Image image(loader, file.string());
    EXPECT_EQ(image.width(), 4);
    EXPECT_EQ(image.height(), 2);
    EXPECT_TRUE(image.img->isOpaque());
    auto& texture = backend.textures.at(image.textureIndex());
    ASSERT_EQ(texture.format, TextureFormat::Bright);
    expectColor(pixelOf(texture.pixels, 0), 0, 0, 0, 0);
    expectColor(pixelOf(texture.pixels, 1), 1, 1, 1, 0.01f);
    expectColor(pixelOf(texture.pixels, 3), 3, 3, 3, 0.02f);
    expectColor(pixelOf(texture.pixels, 7), 0, 0, 3, 0.02f);

    ASSERT_EQ(texture.smallerCopies.size(), 2);
    ASSERT_EQ(texture.smallerCopies[0].size(), 2 * 4);
    ASSERT_EQ(texture.smallerCopies[1].size(), 4);
    expectColor(pixelOf(texture.smallerCopies[0], 0), 0.5f, 0.25f, 0.25f, 0.01f);
    expectColor(pixelOf(texture.smallerCopies[0], 1), 1.75f, 1.25f, 2, 0.02f);
    expectColor(pixelOf(texture.smallerCopies[1], 0), 1.125f, 0.75f, 1.125f, 0.02f);
}

TEST_F(BrightImageTest, UpToWhiteItIsLikeTheOneWithColors)
{
    std::vector<float> values;
    for (int i = 0; i < 300; i++) {
        values.push_back(static_cast<float>(i) / 299);
    }
    write(100, 1, values);
    Image bright(loader, file.string());
    Image colors(loader, file.string(), true);
    EXPECT_EQ(backend.textures.at(colors.textureIndex()).format, TextureFormat::RGBA);
    for (int x = 0; x < 100; x++) {
        Color color = colors.getPixel(x, 0);
        expectColor(pixelOf(backend.textures.at(bright.textureIndex()).pixels, x), color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, 0.004f);
    }
}
