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

// How far the surface goes from one pixel to the next. At the edge of a shape, the pixel on one
// side is much farther away, so this uses the other one. The same at the edge of the picture.
// If both are too far away to matter, it returns zero, and then the pixel is all open.
vec3 alongSurface(ivec2 pixel, vec3 here, ivec2 step) {
    vec3 after = placeAt(pixel + step) - here;
    vec3 before = here - placeAt(pixel - step);
    bool isFirst = any(lessThan(pixel - step, ivec2(0)));
    bool isLast = any(greaterThanEqual(pixel + step, textureSize(depths, 0)));
    vec3 nearer = isFirst || (!isLast && dot(after, after) < dot(before, before)) ? after : before;
    return length(nearer) < occlusion.distance ? nearer : vec3(0.0);
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float open = 1.0;
    if (texelFetch(depths, pixel, 0).r < 1.0) { // otherwise nothing is there
        vec3 here = placeAt(pixel);
        vec3 across = cross(alongSurface(pixel, here, ivec2(0, 1)), alongSurface(pixel, here, ivec2(1, 0)));
        vec3 normal = across / max(length(across), 1e-30);

        // The places are on a spiral with 5 turns, which starts at a different angle in each pixel of 4 x 4
        float away = length(here);
        float height = float(textureSize(depths, 0).y);
        float perDistance = (occlusion.toPlace * vec4(0.0, 0.0, texelFetch(depths, pixel, 0).r, 1.0)).w; // 1 / how far ahead it is
        float reach = min(occlusion.scale * height * occlusion.distance * perDistance, 0.25 * height); // in pixels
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
