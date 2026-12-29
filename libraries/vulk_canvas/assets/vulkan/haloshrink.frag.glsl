#version 450

// Makes a copy that is half as large, for the halos. See numHaloSizes in canvasbackend.h. The WebGPU
// shader does the same.

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) in vec2 uv;

layout(location = 0) out vec4 outColor;

// The color this many of the image's pixels away
vec3 colorAt(float x, float y) {
    return textureLod(image, uv + vec2(x, y) / vec2(textureSize(image, 0)), 0.0).rgb;
}

void main() {
    vec3 corners = colorAt(-1.0, -1.0) + colorAt(1.0, -1.0) + colorAt(-1.0, 1.0) + colorAt(1.0, 1.0);
    outColor = vec4(0.5 * colorAt(0.0, 0.0) + 0.125 * corners, 1.0);
}
