#version 450

// Adds the halos to the frame. See numHaloSizes in canvasbackend.h. The WebGPU shader does the same.

layout(set = 0, binding = 0) uniform sampler2D image;
layout(set = 1, binding = 0) uniform sampler2D shapes; // what the halos are around

layout(push_constant) uniform Constants {
    float strength;
};

layout(location = 0) in vec2 uv;

layout(location = 0) out vec4 outColor;

// The color this many of the image's pixels away
vec3 colorAt(float x, float y) {
    return textureLod(image, uv + vec2(x, y) / vec2(textureSize(image, 0)), 0.0).rgb;
}

vec3 smoothed() {
    vec3 sides = colorAt(-1.0, 0.0) + colorAt(1.0, 0.0) + colorAt(0.0, -1.0) + colorAt(0.0, 1.0);
    vec3 corners = colorAt(-1.0, -1.0) + colorAt(1.0, -1.0) + colorAt(-1.0, 1.0) + colorAt(1.0, 1.0);
    return 0.25 * colorAt(0.0, 0.0) + 0.125 * sides + 0.0625 * corners;
}

// A halo keeps its color, and is never brighter than the shape. At a smooth edge, the shape is only in
// some of a pixel's samples. They all get the same halo, which adds less to the bright ones, so the
// others need more of it. Otherwise the edge would look darker than both of its sides.
void main() {
    vec3 halo = smoothed();
    float brightness = max(max(halo.r, max(halo.g, halo.b)), 1e-6);
    vec3 color = halo / brightness;
    float isShape = textureLod(shapes, uv, 0.0).a;
    vec3 around = (1.0 - isShape) / max(1.0 - isShape * color, 1e-3);
    outColor = vec4(color * around * (1.0 - exp(-strength * brightness)), 0.0);
}
