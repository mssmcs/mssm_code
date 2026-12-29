#version 450

// Adds a smaller copy to the next larger one, for the halos. See numHaloSizes in canvasbackend.h.
// The WebGPU shader does the same.

layout(set = 0, binding = 0) uniform sampler2D image;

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

void main() {
    outColor = vec4(smoothed(), 1.0);
}
