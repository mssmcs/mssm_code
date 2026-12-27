#version 450

// For VulkCanvasBackend. Everything in 2D is triangles, with positions in the canvas's units.

layout(push_constant) uniform Canvas {
    vec2 size;
} canvas;

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;

layout(location = 0) out vec2 fragUv;
layout(location = 1) out vec4 fragColor;

void main() {
    // The canvas has 0, 0 at the top left. Vulkan has -1, -1 there and 1, 1 at the bottom right.
    gl_Position = vec4(position / canvas.size * 2.0 - 1.0, 0.0, 1.0);
    fragUv = uv;
    fragColor = color;
}
