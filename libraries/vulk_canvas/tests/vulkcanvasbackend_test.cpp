#include <deque>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "canvasimageloader.h"
#include "vulk_offscreencanvas.h"

using namespace mssm;

// What can only go wrong with Vulkan, where the program has to wait for the GPU itself. The
// validation layers throw an error when something is changed or destroyed too early.
using VulkCanvasBackendTest = CanvasBackendTest;

TEST_F(VulkCanvasBackendTest, DrawsMoreImagesThanVulkCanvasCan)
{
    CanvasImageLoader loader(backend());
    std::vector<Image> images;
    for (int i = 0; i < 250; i++) {
        images.emplace_back(loader, 1, 1, Color(i, 100, 0));
        canvas->image({i % 100, i / 100}, 1, 1, images.back());
    }
    finish();
    for (int i = 0; i < 250; i++) {
        ASSERT_EQ(at(i % 100, i / 100), Color(i, 100, 0));
    }
}

TEST_F(VulkCanvasBackendTest, ChangesAndDestroysImagesWhileTheGpuDraws)
{
    // draw() waits for the GPU only after the last frame
    CanvasImageLoader loader(backend());
    auto kept = std::make_unique<Image>(loader, 50, 50, BLACK, true);
    std::deque<std::unique_ptr<Image>> temporary;
    pixels = screen->draw(100, 60, [&] {
        for (int i = 0; i <= 50; i++) {
            canvas->beginFrame(100, 60);
            // Each of these is used in 3 frames, so its upload is done before it's destroyed
            temporary.push_back(std::make_unique<Image>(loader, 50, 50, Color(0, 0, i)));
            if (temporary.size() > 3) {
                temporary.pop_front();
            }
            for (int x = 0; x < 50; x++) {
                kept->setPixel(x, i % 50, Color(i, 0, 0));
            }
            kept->updatePixels();
            canvas->image({0, 0}, 50, 50, *kept);
            for (auto& image : temporary) {
                canvas->image({50, 0}, 50, 50, *image);
            }
            canvas->endFrame();
        }
    });
    EXPECT_EQ(at(10, 0), Color(50, 0, 0));
    EXPECT_EQ(at(10, 49), Color(49, 0, 0));
    EXPECT_EQ(at(60, 10), Color(0, 0, 50));
}

TEST_F(VulkCanvasBackendTest, KeepsChangesToImagesWithoutATarget)
{
    CanvasImageLoader loader(backend());
    Image image(loader, 10, 10, RED, true);
    canvas->image({0, 0}, 10, 10, image);
    canvas->endFrame(); // like when the window is minimized
    image.setPixel(0, 0, GREEN);
    image.updatePixels();
    canvas->beginFrame(100, 60);
    canvas->image({0, 0}, 10, 10, image);
    finish();
    EXPECT_EQ(at(0, 0), GREEN);
    EXPECT_EQ(at(9, 9), RED);
}
