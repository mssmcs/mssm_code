#ifndef CANVASBACKENDTEST_H
#define CANVASBACKENDTEST_H

#include <algorithm>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <vector>

#include "canvasbackend.h"
#include "canvasrenderer.h"
#include "color.h"
#include "paths.h"

// The tests in canvasbackend2d_test.cpp, canvasbackendeffects_test.cpp and canvasbackend3d_test.cpp check that a back end
// draws right. What the canvas asks for is tested in canvasrenderer_test.cpp.
//
// To run them for a back end, implement OffscreenCanvas and createOffscreenCanvas in its tests,
// and add the tests with mssm_add_canvas_backend_tests from CanvasBackendTest.cmake.

// A back end that draws to a picture instead of a window
class OffscreenCanvas
{
public:
    virtual ~OffscreenCanvas() = default;

    virtual mssm::CanvasBackend& backend() = 0;

    // Makes a picture of this size, calls drawFrame, which calls backend().draw() once, and
    // returns the picture's pixels, one row after the other
    virtual std::vector<mssm::Color> draw(int width, int height, const std::function<void()>& drawFrame) = 0;

    // With 4 samples per pixel, some versions of Mesa's software GPU (llvmpipe) let half of a
    // pixel through on the left and top of a clip rectangle. Everything else must be exact.
    virtual bool mustClipExactly() const = 0;
};

// This computer has nothing that the back end can draw with, so the tests are skipped
struct NoGpu : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

// Each back end's tests have their own. It throws NoGpu if there is none. The tests fail with
// any other exception.
std::unique_ptr<OffscreenCanvas> createOffscreenCanvas();

// Draws on a 100 x 60 black canvas
class CanvasBackendTest : public ::testing::Test
{
protected:
    std::filesystem::path assets = std::filesystem::path(Paths::executablePath()).parent_path() / "assets";
    std::unique_ptr<OffscreenCanvas> screen;
    std::unique_ptr<mssm::CanvasRenderer> canvas;
    std::vector<mssm::Color> pixels;
    int pixelWidth{100};

    void SetUp() override
    {
        try {
            screen = createOffscreenCanvas();
        }
        catch (const NoGpu& e) {
            GTEST_SKIP() << e.what();
        }
        canvas = std::make_unique<mssm::CanvasRenderer>(backend());
        canvas->beginFrame(100, 60);
    }

    mssm::CanvasBackend& backend() { return screen->backend(); }

    // scale: how many pixels each canvas unit has
    void finish(int scale = 1)
    {
        pixelWidth = 100 * scale;
        pixels = screen->draw(100 * scale, 60 * scale, [&] { canvas->endFrame(); });
    }

    mssm::Color at(int x, int y) const { return pixels.at(y * pixelWidth + x); }

    bool mustClipExactly() const { return screen->mustClipExactly(); }

    int numDrawn() const
    {
        return static_cast<int>(std::count_if(pixels.begin(), pixels.end(), [](auto& c) { return !(c == mssm::BLACK); }));
    }
};

#endif // CANVASBACKENDTEST_H
