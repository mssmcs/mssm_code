#version 450

// For text. The image only says how opaque each pixel is.

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) in vec2 fragUv;
layout(location = 1) in vec4 fragColor;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(fragColor.rgb, fragColor.a * texture(image, fragUv).r);
}
