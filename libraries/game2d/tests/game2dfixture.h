#ifndef GAME2DFIXTURE_H
#define GAME2DFIXTURE_H

#include "canvasimageloader.h"
#include "canvasrenderer.h"
#include "game2d.h"
#include "paths.h"
#include "softwarebackend.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <string>

// Draws on a 40 x 30 black canvas
class Game2dTest : public ::testing::Test
{
protected:
    std::filesystem::path assets = std::filesystem::path(Paths::executablePath()).parent_path() / "assets";
    std::string file = (std::filesystem::temp_directory_path() / "game2d_sprite_test.png").string();
    SoftwareBackend backend;
    mssm::CanvasImageLoader loader{backend};
    std::unique_ptr<mssm::CanvasRenderer> canvas;

    void SetUp() override
    {
        std::filesystem::remove_all(assets);
        std::filesystem::create_directories(assets);
        std::filesystem::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<mssm::CanvasRenderer>(backend);
        canvas->beginFrame(40, 30);

        // Six frames of 2 x 2 pixels, in 3 columns. Each one's left half has a color of its
        // own, and its right half is white.
        mssm::Image image(loader, 6, 4, mssm::WHITE, true);
        const mssm::Color colors[] = {mssm::RED, mssm::GREEN, mssm::BLUE, mssm::YELLOW, mssm::CYAN, mssm::PURPLE};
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
        std::filesystem::remove_all(assets);
        std::filesystem::remove(file);
    }

    mssm::SpriteSheet makeSheet() { return mssm::SpriteSheet(loader, file, 2, 2, mssm::ImageStyle::pixelArt); }
};

#endif // GAME2DFIXTURE_H
