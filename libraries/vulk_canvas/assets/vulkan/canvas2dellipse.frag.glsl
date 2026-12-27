#version 450

// The WebGPU shader does the same, so a program looks the same with both

layout(location = 0) in vec2 fromCenter;
layout(location = 1) flat in vec2 radius;
layout(location = 2) flat in vec4 border;
layout(location = 3) flat in vec4 fill;

layout(location = 0) out vec4 outColor;

void main() {
    // How far the pixel is outside of the edge (or inside, if negative), in the canvas's units.
    // This is exact for a circle, and close to it near the edge of an ellipse.
    float size = length(fromCenter / radius); // 1 at the edge
    float slope = length(fromCenter / (radius * radius));
    float outside = (size - 1.0) * (slope > 0.0 ? size / slope : min(radius.x, radius.y));

    // How much of the pixel is inside of the edge, and on the border, which is 1 unit wide
    float pixelsPerUnit = 1.0 / fwidth(fromCenter.y);
    float pixels = outside * pixelsPerUnit;
    float halfLine = 0.5 * pixelsPerUnit;
    float inside = clamp(0.5 - pixels, 0.0, 1.0);
    float onBorder = clamp(0.5 - (pixels - halfLine), 0.0, 1.0) - clamp(0.5 - (pixels + halfLine), 0.0, 1.0);

    // The border goes on top of the fill
    float borderAlpha = border.a * onBorder;
    float fillAlpha = fill.a * inside * (1.0 - borderAlpha);
    float alpha = borderAlpha + fillAlpha;
    if (alpha <= 0.0) {
        discard;
    }
    outColor = vec4((border.rgb * borderAlpha + fill.rgb * fillAlpha) / alpha, alpha);
}
