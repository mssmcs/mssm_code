#version 450

// For VulkCanvasBackend. Everything in 2D is triangles, with positions in the canvas's units.

layout(push_constant) uniform Canvas {
    vec2 size;
} canvas;

// The same as CanvasEllipse in canvasbackend.h
struct Ellipse {
    float radiusX;
    float radiusY;
    uint fill;
};
layout(std430, set = 1, binding = 0) readonly buffer Ellipses {
    Ellipse ellipses[]; // has one that isn't used if there are none
};

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
layout(location = 3) in uint kind;

layout(location = 0) out vec2 fragUv;
layout(location = 1) flat out vec4 fragColor;
layout(location = 2) flat out uint fragKind;
layout(location = 3) flat out vec2 fragRadius; // these are only for ellipses
layout(location = 4) flat out vec4 fragFill;

void main() {
    // The canvas has 0, 0 at the top left. Vulkan has -1, -1 there and 1, 1 at the bottom right.
    gl_Position = vec4(position / canvas.size * 2.0 - 1.0, 0.0, 1.0);
    fragUv = uv;
    fragColor = color;
    fragKind = kind;
    fragRadius = vec2(1.0);
    fragFill = vec4(0.0);
    if ((kind & 3u) == 3u) {
        Ellipse ellipse = ellipses[kind >> 2u];
        fragRadius = vec2(ellipse.radiusX, ellipse.radiusY);
        fragFill = unpackUnorm4x8(ellipse.fill);
    }
}
