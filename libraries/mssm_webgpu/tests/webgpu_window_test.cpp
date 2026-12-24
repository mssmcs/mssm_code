#include <chrono>
#include <gtest/gtest.h>
#include <iostream>
#include <stdexcept>
#include <thread>

#include <GLFW/glfw3.h>

#include "webgpu_canvas_backend.h"
#include "webgpu_context.h"
#include "webgpu_glfw_surface.h"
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

    float scale{};
    glfwGetWindowContentScale(window, &scale, nullptr);
    std::cout << "Window: " << frame.width << " x " << frame.height << ", " << scale << " pixels per unit" << std::endl;
}
