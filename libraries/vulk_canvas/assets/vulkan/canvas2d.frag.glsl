#version 450

// See CanvasKind in canvasbackend.h. The WebGPU shader does the same, so a program looks the same
// with both.

layout(set = 0, binding = 0) uniform sampler2D images[16]; // the ones in CanvasDraw::textures

layout(location = 0) in vec2 fragUv;
layout(location = 1) flat in vec4 fragColor;
layout(location = 2) flat in uint fragKind;
layout(location = 3) flat in vec2 fragRadius;
layout(location = 4) flat in vec4 fragFill;

layout(location = 0) out vec4 outColor;

// Not every graphics card can use a different image for each pixel without a switch
vec4 colorInImage(uint index, vec2 uv) {
    switch (index) {
        case 0u: return textureLod(images[0], uv, 0.0);
        case 1u: return textureLod(images[1], uv, 0.0);
        case 2u: return textureLod(images[2], uv, 0.0);
        case 3u: return textureLod(images[3], uv, 0.0);
        case 4u: return textureLod(images[4], uv, 0.0);
        case 5u: return textureLod(images[5], uv, 0.0);
        case 6u: return textureLod(images[6], uv, 0.0);
        case 7u: return textureLod(images[7], uv, 0.0);
        case 8u: return textureLod(images[8], uv, 0.0);
        case 9u: return textureLod(images[9], uv, 0.0);
        case 10u: return textureLod(images[10], uv, 0.0);
        case 11u: return textureLod(images[11], uv, 0.0);
        case 12u: return textureLod(images[12], uv, 0.0);
        case 13u: return textureLod(images[13], uv, 0.0);
        case 14u: return textureLod(images[14], uv, 0.0);
        default: return textureLod(images[15], uv, 0.0);
    }
}

vec4 ellipseColor(vec2 fromCenter, vec2 radius, vec4 border, vec4 fill, float unitsPerPixel) {
    // How far the pixel is outside of the edge (or inside, if negative), in the canvas's units.
    // This is exact for a circle, and close to it near the edge of an ellipse.
    float size = length(fromCenter / radius); // 1 at the edge
    float slope = length(fromCenter / (radius * radius));
    float outside = (size - 1.0) * (slope > 0.0 ? size / slope : min(radius.x, radius.y));

    // How much of the pixel is inside of the edge, and on the border, which is 1 unit wide
    float pixelsPerUnit = 1.0 / unitsPerPixel;
    float pixels = outside * pixelsPerUnit;
    float halfLine = 0.5 * pixelsPerUnit;
    float inside = clamp(0.5 - pixels, 0.0, 1.0);
    float onBorder = clamp(0.5 - (pixels - halfLine), 0.0, 1.0) - clamp(0.5 - (pixels + halfLine), 0.0, 1.0);

    // The border goes on top of the fill
    float borderAlpha = border.a * onBorder;
    float fillAlpha = fill.a * inside * (1.0 - borderAlpha);
    float alpha = borderAlpha + fillAlpha;
    if (alpha <= 0.0) {
        return vec4(0.0);
    }
    return vec4((border.rgb * borderAlpha + fill.rgb * fillAlpha) / alpha, alpha);
}

void main() {
    float unitsPerPixel = fwidth(fragUv.y); // the changes are only known before the code depends on the pixel
    uint index = fragKind >> 2u;
    switch (fragKind & 3u) {
        case 0u: outColor = fragColor; break;
        case 1u: outColor = fragColor * colorInImage(index, fragUv); break;
        case 2u: outColor = vec4(fragColor.rgb, fragColor.a * colorInImage(index, fragUv).r); break;
        default: outColor = ellipseColor(fragUv, fragRadius, fragColor, fragFill, unitsPerPixel); break;
    }
}
