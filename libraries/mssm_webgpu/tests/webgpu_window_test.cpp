#include <chrono>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>

#include <GLFW/glfw3.h>

#include "webgpu_canvas_backend.h"
#include "webgpu_context.h"
#include "webgpu_glfw_surface.h"
#include "webgpu_lasting_backend.h"
#include "webgpu_surface.h"

using namespace mssm;

// Opens a real window, so this is skipped on computers with no screen
class WebGpuWindowTest : public ::testing::Test
{
protected:
    GLFWwindow* window{nullptr};

    void SetUp() override
    {
        if (!glfwInit()) {
            GTEST_SKIP() << "no screen";
        }
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        window = glfwCreateWindow(320, 200, "WebGPU test", nullptr, nullptr);
        if (!window) {
            GTEST_SKIP() << "could not open a window";
        }
    }
    void TearDown() override { glfwTerminate(); }
};

TEST_F(WebGpuWindowTest, ShowsFramesBeforeAndAfterResizing)
{
    WebGpuContext context;
    auto handle = createWebGpuSurface(context.getInstance(), window);
    try {
        context.connect(handle.get());
    }
    catch (const std::runtime_error& e) {
        GTEST_SKIP() << e.what();
    }
    WebGpuSurface surface(context, std::move(handle));
    WebGpuCanvasBackend backend(context, surface.getFormat());

    CanvasFrame frame;
    frame.background = RED;

    // Returns how many of 5 frames reached the window. A frame can be missed while it opens.
    auto showFrames = [&] {
        int numShown = 0;
        for (int tries = 0; tries < 100 && numShown < 5; tries++) {
            glfwPollEvents();
            glfwGetWindowSize(window, &frame.width, &frame.height);
            int width{};
            int height{};
            glfwGetFramebufferSize(window, &width, &height);
            if (auto view = surface.beginFrame(width, height)) {
                backend.setTarget(view, width, height);
                backend.draw(frame);
                surface.present();
                numShown++;
            }
            else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        return numShown;
    };

    EXPECT_EQ(showFrames(), 5);
    glfwSetWindowSize(window, 400, 300);
    EXPECT_EQ(showFrames(), 5);

    // Losing the GPU doesn't end the program
    wgpuDeviceDestroy(context.getDevice());
    EXPECT_EQ(surface.beginFrame(400, 300), nullptr);
    EXPECT_TRUE(context.isLost());

    float scale{};
    glfwGetWindowContentScale(window, &scale, nullptr);
    std::cout << "Window: " << frame.width << " x " << frame.height << ", " << scale << " pixels per unit" << std::endl;
}

// Connects again after each way to lose the GPU, or without losing it
class WebGpuLostWindowTest : public WebGpuWindowTest
{
protected:
    enum class Lost { Never, BetweenFrames, BeforeDrawing, BeforePresent };

    void connectAgainAfter(Lost when)
    {
        if (!window) {
            return; // skipped
        }
        WebGpuContext context;
        std::unique_ptr<WebGpuSurface> surface;
        auto connect = [&] {
            auto handle = createWebGpuSurface(context.getInstance(), window);
            context.connect(handle.get());
            surface = std::make_unique<WebGpuSurface>(context, std::move(handle));
        };
        try {
            connect();
        }
        catch (const std::runtime_error& e) {
            GTEST_SKIP() << e.what();
        }
        WebGpuLastingBackend backend(context, surface->getFormat());
        auto drawFrame = [&](Lost lost) {
            WGPUTextureView view = nullptr;
            for (int tries = 0; tries < 100 && !view; tries++) {
                glfwPollEvents();
                view = surface->beginFrame(320, 200);
                if (!view) { // the window can still be opening
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            }
            ASSERT_TRUE(view);
            backend.setTarget(view, 320, 200);
            if (lost == Lost::BeforeDrawing) {
                wgpuDeviceDestroy(context.getDevice());
            }
            CanvasFrame frame;
            frame.width = 320;
            frame.height = 200;
            backend.draw(frame);
            if (lost == Lost::BeforePresent) {
                wgpuDeviceDestroy(context.getDevice());
            }
            surface->present();
            if (lost == Lost::BetweenFrames) {
                wgpuDeviceDestroy(context.getDevice());
            }
        };
        drawFrame(Lost::Never);
        drawFrame(when);
        const bool isStuck = when == Lost::BeforeDrawing || when == Lost::BeforePresent;
        EXPECT_EQ(context.isLost(), when != Lost::Never);
        EXPECT_EQ(surface->isStuck(), isStuck);

        backend.disconnect();
        surface.reset();
        context.disconnect();
        if (isStuck) { // see WebGpuSurface::isStuck
            window = glfwCreateWindow(320, 200, "WebGPU test 2", nullptr, nullptr);
            ASSERT_TRUE(window);
        }
        connect();
        backend.reconnect(context, surface->getFormat());
        EXPECT_FALSE(context.isLost());
        drawFrame(Lost::Never);
        EXPECT_FALSE(context.isLost());
    }
};

TEST_F(WebGpuLostWindowTest, ConnectsAgainWithoutLosingTheGpu) { connectAgainAfter(Lost::Never); }
TEST_F(WebGpuLostWindowTest, ConnectsAgainAfterLosingItBetweenFrames) { connectAgainAfter(Lost::BetweenFrames); }
TEST_F(WebGpuLostWindowTest, ConnectsAgainAfterLosingItBeforeDrawing) { connectAgainAfter(Lost::BeforeDrawing); }
TEST_F(WebGpuLostWindowTest, ConnectsAgainAfterLosingItBeforePresent) { connectAgainAfter(Lost::BeforePresent); }
