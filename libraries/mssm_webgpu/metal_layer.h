#ifndef METAL_LAYER_H
#define METAL_LAYER_H

struct GLFWwindow;

namespace mssm {

// Mac only: gives a GLFW window a layer that Metal can draw to, and returns it (a CAMetalLayer*).
// The window owns the layer.
void* addMetalLayer(GLFWwindow* window);

} // namespace mssm

#endif // METAL_LAYER_H
