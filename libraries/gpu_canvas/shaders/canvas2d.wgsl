// Shapes, pictures, text and circles in 2D

// The same as CanvasEllipse in canvasbackend.h
struct Ellipse {
    radiusX: f32,
    radiusY: f32,
    fill: u32,
}

@group(0) @binding(0) var<uniform> canvasSize: vec2f;
@group(0) @binding(1) var<storage, read> ellipses: array<Ellipse>; // has one that isn't used if there are none

// The ones in CanvasDraw::textures. WebGPU has no arrays of them.
@group(1) @binding(0) var texture0: texture_2d<f32>;
@group(1) @binding(16) var sampler0: sampler;
@group(1) @binding(1) var texture1: texture_2d<f32>;
@group(1) @binding(17) var sampler1: sampler;
@group(1) @binding(2) var texture2: texture_2d<f32>;
@group(1) @binding(18) var sampler2: sampler;
@group(1) @binding(3) var texture3: texture_2d<f32>;
@group(1) @binding(19) var sampler3: sampler;
@group(1) @binding(4) var texture4: texture_2d<f32>;
@group(1) @binding(20) var sampler4: sampler;
@group(1) @binding(5) var texture5: texture_2d<f32>;
@group(1) @binding(21) var sampler5: sampler;
@group(1) @binding(6) var texture6: texture_2d<f32>;
@group(1) @binding(22) var sampler6: sampler;
@group(1) @binding(7) var texture7: texture_2d<f32>;
@group(1) @binding(23) var sampler7: sampler;
@group(1) @binding(8) var texture8: texture_2d<f32>;
@group(1) @binding(24) var sampler8: sampler;
@group(1) @binding(9) var texture9: texture_2d<f32>;
@group(1) @binding(25) var sampler9: sampler;
@group(1) @binding(10) var texture10: texture_2d<f32>;
@group(1) @binding(26) var sampler10: sampler;
@group(1) @binding(11) var texture11: texture_2d<f32>;
@group(1) @binding(27) var sampler11: sampler;
@group(1) @binding(12) var texture12: texture_2d<f32>;
@group(1) @binding(28) var sampler12: sampler;
@group(1) @binding(13) var texture13: texture_2d<f32>;
@group(1) @binding(29) var sampler13: sampler;
@group(1) @binding(14) var texture14: texture_2d<f32>;
@group(1) @binding(30) var sampler14: sampler;
@group(1) @binding(15) var texture15: texture_2d<f32>;
@group(1) @binding(31) var sampler15: sampler;

struct Vertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) color: vec4f,
    @location(2) @interpolate(flat) kind: u32,
    @location(3) @interpolate(flat) radius: vec2f, // these are only for ellipses
    @location(4) @interpolate(flat) fill: vec4f,
}

// The canvas has 0, 0 at the top left. WebGPU has -1, 1 there and 1, -1 at the bottom right.
@vertex
fn vertexMain(@location(0) position: vec2f, @location(1) uv: vec2f, @location(2) color: vec4f, @location(3) kind: u32) -> Vertex {
    let scaled = position / canvasSize * 2.0 - 1.0;
    var vertex = Vertex(vec4f(scaled.x, -scaled.y, 0.0, 1.0), uv, color, kind, vec2f(1.0), vec4f(0.0));
    if ((kind & 3u) == 3u) {
        let ellipse = ellipses[kind >> 2u];
        vertex.radius = vec2f(ellipse.radiusX, ellipse.radiusY);
        vertex.fill = unpack4x8unorm(ellipse.fill);
    }
    return vertex;
}

fn colorInTexture(index: u32, uv: vec2f) -> vec4f {
    switch (index) {
        case 0u: { return textureSampleLevel(texture0, sampler0, uv, 0.0); }
        case 1u: { return textureSampleLevel(texture1, sampler1, uv, 0.0); }
        case 2u: { return textureSampleLevel(texture2, sampler2, uv, 0.0); }
        case 3u: { return textureSampleLevel(texture3, sampler3, uv, 0.0); }
        case 4u: { return textureSampleLevel(texture4, sampler4, uv, 0.0); }
        case 5u: { return textureSampleLevel(texture5, sampler5, uv, 0.0); }
        case 6u: { return textureSampleLevel(texture6, sampler6, uv, 0.0); }
        case 7u: { return textureSampleLevel(texture7, sampler7, uv, 0.0); }
        case 8u: { return textureSampleLevel(texture8, sampler8, uv, 0.0); }
        case 9u: { return textureSampleLevel(texture9, sampler9, uv, 0.0); }
        case 10u: { return textureSampleLevel(texture10, sampler10, uv, 0.0); }
        case 11u: { return textureSampleLevel(texture11, sampler11, uv, 0.0); }
        case 12u: { return textureSampleLevel(texture12, sampler12, uv, 0.0); }
        case 13u: { return textureSampleLevel(texture13, sampler13, uv, 0.0); }
        case 14u: { return textureSampleLevel(texture14, sampler14, uv, 0.0); }
        default: { return textureSampleLevel(texture15, sampler15, uv, 0.0); }
    }
}

fn ellipseColor(fromCenter: vec2f, radius: vec2f, border: vec4f, fill: vec4f, unitsPerPixel: f32) -> vec4f {
    // How far the pixel is outside of the edge (or inside, if negative), in the canvas's units.
    // This is exact for a circle, and close to it near the edge of an ellipse.
    let size = length(fromCenter / radius); // 1 at the edge
    let slope = length(fromCenter / (radius * radius));
    let outside = (size - 1.0) * select(min(radius.x, radius.y), size / slope, slope > 0.0);

    // How much of the pixel is inside of the edge, and on the border, which is 1 unit wide
    let pixelsPerUnit = 1.0 / unitsPerPixel;
    let pixels = outside * pixelsPerUnit;
    let halfLine = 0.5 * pixelsPerUnit;
    let inside = clamp(0.5 - pixels, 0.0, 1.0);
    let onBorder = clamp(0.5 - (pixels - halfLine), 0.0, 1.0) - clamp(0.5 - (pixels + halfLine), 0.0, 1.0);

    // The border goes on top of the fill
    let borderAlpha = border.a * onBorder;
    let fillAlpha = fill.a * inside * (1.0 - borderAlpha);
    let alpha = borderAlpha + fillAlpha;
    if (alpha <= 0.0) {
        return vec4f(0.0); // Direct3D's compiler doesn't allow discard in a function that returns something
    }
    return vec4f((border.rgb * borderAlpha + fill.rgb * fillAlpha) / alpha, alpha);
}

// See CanvasKind in canvasbackend.h. The Vulkan shader does the same, so a program looks the same with both.
@fragment
fn fragmentMain(vertex: Vertex) -> @location(0) vec4f {
    let unitsPerPixel = fwidth(vertex.uv.y); // the changes are only known before the code depends on the pixel
    let index = vertex.kind >> 2u;
    var color = vertex.color;
    switch (vertex.kind & 3u) {
        case 0u: {}
        case 1u: { color *= colorInTexture(index, vertex.uv); }
        case 2u: { color.a *= colorInTexture(index, vertex.uv).r; }
        default: { color = ellipseColor(vertex.uv, vertex.radius, vertex.color, vertex.fill, unitsPerPixel); }
    }
    return color;
}
