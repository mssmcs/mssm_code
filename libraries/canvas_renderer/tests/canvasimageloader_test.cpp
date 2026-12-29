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
