#include "metal_layer.h"

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

namespace mssm {

void* addMetalLayer(GLFWwindow* window)
{
    @autoreleasepool {
        NSWindow* cocoaWindow = glfwGetCocoaWindow(window);
        CAMetalLayer* layer = [CAMetalLayer layer];

        // One layer pixel for each screen pixel, so pictures are sharp on Retina screens
        layer.contentsScale = cocoaWindow.backingScaleFactor;

        NSView* view = cocoaWindow.contentView;
        view.layer = layer;
        view.wantsLayer = YES;
        return layer;
    }
}

} // namespace mssm
