#version 450

// For ambient occlusion: how open each pixel is. See CanvasOcclusion in canvasbackend.h. The WebGPU
// shader does the same.

layout(set = 0, binding = 0) uniform sampler2D depths;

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

vec3 shorter(vec3 a, vec3 b) {
    return dot(a, a) < dot(b, b) ? a : b;
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float open = 1.0;
    if (texelFetch(depths, pixel, 0).r < 1.0) { // otherwise nothing is there
        // The pixels next to this one tell how the surface leans. At the edge of a shape, the one
        // on the other side is much farther away.
        vec3 here = placeAt(pixel);
        vec3 right = shorter(placeAt(pixel + ivec2(1, 0)) - here, here - placeAt(pixel - ivec2(1, 0)));
        vec3 down = shorter(placeAt(pixel + ivec2(0, 1)) - here, here - placeAt(pixel - ivec2(0, 1)));
        vec3 across = cross(down, right);
        vec3 normal = across / max(length(across), 1e-30);

        // The places are on a spiral with 5 turns, which starts at a different angle in each pixel of 4 x 4
        float away = length(here);
        float height = float(textureSize(depths, 0).y);
        float reach = min(occlusion.scale * height * occlusion.distance / away, 0.25 * height); // in pixels
        float start = float(((pixel.x & 3) * 5 + (pixel.y & 3) * 4) & 15) * 0.3927;
        float sum = 0.0;
        for (int i = 0; i < 12; i++) {
            float part = (float(i) + 0.5) / 12.0;
            float angle = part * 31.416 + start;
            vec3 toPlace = placeAt(pixel + ivec2(roundEven(reach * part * vec2(cos(angle), sin(angle))))) - here;
            float squared = dot(toPlace, toPlace);
            float above = dot(toPlace, normal) - 0.002 * away; // depths aren't exact, so flat ground isn't quite flat
            float near = max(1.0 - squared / (occlusion.distance * occlusion.distance), 0.0);
            sum += near * max(above, 0.0) / sqrt(squared + 1e-9);
        }
        open = clamp(1.0 - occlusion.strength * sum / 12.0, 0.0, 1.0);
    }
    outColor = vec4(open);
}
