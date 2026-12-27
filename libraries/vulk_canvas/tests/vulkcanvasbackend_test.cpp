#include <algorithm>
#include <deque>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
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

TEST_F(VulkCanvasBackendTest, PrintsNoNeedlessMessages)
{
    canvas.reset();
    screen.reset();
    testing::internal::CaptureStderr();
    screen = createOffscreenCanvas();
    canvas = std::make_unique<CanvasRenderer>(backend());
    canvas->beginFrame(100, 60);
    canvas->setCameraParams({0, 0, 10}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->line3d({-1, 0, 0}, {1, 0, 0}, WHITE); // the first 3D shape makes all the 3D pipelines
    finish();
    EXPECT_GT(numDrawn(), 0);
    const std::string printed = testing::internal::GetCapturedStderr();
    EXPECT_FALSE(printed.contains("vkCreateGraphicsPipelines")) << printed;
    EXPECT_FALSE(printed.contains("Loading layer library")) << printed;
}

TEST_F(VulkCanvasBackendTest, DestroysMeshesWhileTheGpuDraws)
{
    CanvasMeshLoader loader(backend());
    canvas->setCameraParams({0, 0, 10}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->setLightParams({0, 0, 1000}, WHITE);
    mat4x4 model;
    mat4x4_identity(model);
    std::deque<std::unique_ptr<StaticMesh>> meshes;

    pixels = screen->draw(100, 60, [&] {
        for (int i = 0; i <= 50; i++) {
            TriangularMesh<Vertex3dUV> triangle;
            for (auto [x, y] : {std::pair{-100, -100}, {100, -100}, {0, 100}}) {
                triangle.vertices.push_back(Vertex3dUV{Vec3d(x, y, 0), Vec3d{0, 0, 1}, Color(i, 0, 0), Vec2f{0, 0}});
            }
            triangle.indices = {0, 1, 2};

            canvas->beginFrame(100, 60);
            // Each of these is used in 3 frames, so its upload is done before it's destroyed
            meshes.push_back(std::make_unique<StaticMesh>(loader, triangle));
            if (meshes.size() > 3) {
                meshes.pop_front();
            }
            for (auto& mesh : meshes) {
                canvas->drawMesh(*mesh, model, {.glows = true});
            }
            canvas->endFrame();
        }
    });
    EXPECT_EQ(at(50, 30), Color(50, 0, 0)); // the last one, because all are equally far away
}

TEST_F(VulkCanvasBackendTest, MeasuresHowLongTheGraphicsCardDraws)
{
    auto& vulkan = dynamic_cast<VulkCanvasBackend&>(backend());
    auto drawFrames = [&](int numShapes) {
        std::vector<double> times;
        screen->draw(100, 60, [&] {
            for (int i = 0; i < 9; i++) {
                canvas->beginFrame(100, 60);
                for (int j = 0; j < numShapes; j++) {
                    canvas->rect({0, 0}, 100, 60, TRANSPARENT, Color(255, 0, 0, 10));
                }
                canvas->endFrame();
                times.push_back(vulkan.getDrawingMs());
            }
        });
        std::ranges::sort(times);
        return times[times.size() / 2];
    };
    EXPECT_EQ(drawFrames(1), 0) << "nobody asked for it";
    vulkan.measureDrawing();
    drawFrames(1);
    double few = drawFrames(1);
    drawFrames(2000);
    double many = drawFrames(2000);
    EXPECT_GT(few, 0);
    EXPECT_GT(many, 3 * few);
}
