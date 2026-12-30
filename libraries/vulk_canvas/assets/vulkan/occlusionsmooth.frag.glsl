#version 450

// For ambient occlusion: hides the pattern that occlusion.frag.glsl makes. The WebGPU shader does the same.

layout(set = 0, binding = 0) uniform sampler2D depths;
layout(set = 0, binding = 1) uniform sampler2D openness;

// See CanvasOcclusion in canvasbackend.h
layout(push_constant) uniform Occlusion {
    mat4 toPlace;
    float distance;
    float strength;
    float scale;
} occlusion;

layout(location = 0) out vec4 outColor;

ivec2 inside(ivec2 pixel) {
    return clamp(pixel, ivec2(0), textureSize(depths, 0) - 1);
}

// Where what this pixel shows is from the camera
vec3 placeAt(ivec2 anyPixel) {
    ivec2 pixel = inside(anyPixel);
    vec2 across = (vec2(pixel) + 0.5) / vec2(textureSize(depths, 0));
    vec4 place = occlusion.toPlace * vec4(across.x * 2.0 - 1.0, 1.0 - across.y * 2.0, texelFetch(depths, pixel, 0).r, 1.0);
    return place.xyz / place.w;
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 here = placeAt(pixel);
    float sum = 0.0;
    float weights = 0.0;
    for (int y = -2; y < 2; y++) {
        for (int x = -2; x < 2; x++) {
            ivec2 other = inside(pixel + ivec2(x, y));
            float weight = max(1.0 - length(placeAt(other) - here) / (0.5 * occlusion.distance), 0.001);
            sum += weight * texelFetch(openness, other, 0).r;
            weights += weight;
        }
    }
    outColor = vec4(sum / weights);
}
