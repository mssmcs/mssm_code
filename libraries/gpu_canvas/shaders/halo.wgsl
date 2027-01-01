// Makes the halos. See numHaloSizes in canvasbackend.h. The Vulkan shaders do the same.

@group(0) @binding(0) var image: texture_2d<f32>;
@group(0) @binding(1) var textureSampler: sampler;
@group(1) @binding(0) var shapes: texture_2d<f32>; // what the halos are around
@group(1) @binding(1) var<uniform> strength: f32;

struct Vertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

// One triangle that is larger than the texture
@vertex
fn vertexMain(@builtin(vertex_index) index: u32) -> Vertex {
    let uv = vec2f(f32(index & 1u) * 2.0, f32(index >> 1u) * 2.0);
    return Vertex(vec4f(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0), uv);
}

// The color this many of the image's pixels away
fn colorAt(uv: vec2f, x: f32, y: f32) -> vec3f {
    return textureSampleLevel(image, textureSampler, uv + vec2f(x, y) / vec2f(textureDimensions(image)), 0.0).rgb;
}

@fragment
fn shrinkMain(vertex: Vertex) -> @location(0) vec4f {
    let uv = vertex.uv;
    let corners = colorAt(uv, -1.0, -1.0) + colorAt(uv, 1.0, -1.0) + colorAt(uv, -1.0, 1.0) + colorAt(uv, 1.0, 1.0);
    return vec4f(0.5 * colorAt(uv, 0.0, 0.0) + 0.125 * corners, 1.0);
}

fn smoothed(uv: vec2f) -> vec3f {
    let sides = colorAt(uv, -1.0, 0.0) + colorAt(uv, 1.0, 0.0) + colorAt(uv, 0.0, -1.0) + colorAt(uv, 0.0, 1.0);
    let corners = colorAt(uv, -1.0, -1.0) + colorAt(uv, 1.0, -1.0) + colorAt(uv, -1.0, 1.0) + colorAt(uv, 1.0, 1.0);
    return 0.25 * colorAt(uv, 0.0, 0.0) + 0.125 * sides + 0.0625 * corners;
}

@fragment
fn growMain(vertex: Vertex) -> @location(0) vec4f {
    return vec4f(smoothed(vertex.uv), 1.0);
}

// A halo keeps its color, and is never brighter than the shape. At a smooth edge, the shape is only in
// some of a pixel's samples. They all get the same halo, which adds less to the bright ones, so the
// others need more of it. Otherwise the edge would look darker than both of its sides.
@fragment
fn addMain(vertex: Vertex) -> @location(0) vec4f {
    let halo = smoothed(vertex.uv);
    let brightness = max(max(halo.r, max(halo.g, halo.b)), 1e-6);
    let color = halo / brightness;
    let isShape = textureSampleLevel(shapes, textureSampler, vertex.uv, 0.0).a;
    let around = (1.0 - isShape) / max(1.0 - isShape * color, vec3f(1e-3));
    return vec4f(color * around * (1.0 - exp(-strength * brightness)), 0.0);
}
