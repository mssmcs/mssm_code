#version 450

// For images, and for plain shapes, which use a white image

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) in vec2 fragUv;
layout(location = 1) in vec4 fragColor;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = fragColor * texture(image, fragUv);
}
