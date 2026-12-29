#version 450

// Draws what the halos are made from. Dark colors have much weaker ones, because they don't look
// like a light. The alpha says how much of a pixel is something with a halo. The WebGPU shader does the same.

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 2) in vec2 fragUv;
layout(location = 3) in vec4 fragColor;
layout(location = 4) flat in vec2 glows; // the second one is how strong the halo is

layout(location = 0) out vec4 outColor;

void main() {
    vec4 color = fragColor * texture(image, fragUv);
    if (glows.y <= 0.0) {
        outColor = vec4(0.0); // a copy of the same mesh without a halo
        return;
    }
    float brightness = max(color.r, max(color.g, color.b));
    outColor = vec4(color.rgb * (brightness * brightness * glows.y), color.a);
}
