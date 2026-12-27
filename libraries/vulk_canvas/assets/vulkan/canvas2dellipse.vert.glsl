#version 450

// For VulkCanvasBackend. Each instance is an ellipse, and becomes a rectangle a bit larger than it.
// The fragment shader decides which pixels are in the ellipse.

layout(push_constant) uniform Canvas {
    vec2 size;
} canvas;

layout(location = 0) in vec2 center;
layout(location = 1) in vec2 radius;
layout(location = 2) in vec4 border;
layout(location = 3) in vec4 fill;

layout(location = 0) out vec2 fromCenter;
layout(location = 1) flat out vec2 fragRadius;
layout(location = 2) flat out vec4 fragBorder;
layout(location = 3) flat out vec4 fragFill;

const vec2 corners[6] = {vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1)};

void main() {
    // Half of the border is outside of the ellipse, and the edge is blended
    fromCenter = corners[gl_VertexIndex] * (radius + 1.5);
    gl_Position = vec4((center + fromCenter) / canvas.size * 2.0 - 1.0, 0.0, 1.0);
    fragRadius = radius;
    fragBorder = border;
    fragFill = fill;
}
