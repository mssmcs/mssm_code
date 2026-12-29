// Ink spreads over new land, and paint flows in behind it.
//
// The layers have one pixel for each pixel of the land. The state has one for each tile, and one more
// tile on each side: red is how far the ink is, green how far the paint is, and blue how wet it is.

@group(0) @binding(0) var smoothSampler: sampler; // blends between pixels, and doesn't repeat
@group(0) @binding(1) var paperLayer: texture_2d<f32>;
@group(0) @binding(2) var inkLayer: texture_2d<f32>;
@group(0) @binding(3) var paintLayer: texture_2d<f32>;
@group(0) @binding(4) var flowLayer: texture_2d<f32>; // paint gets to the bright pixels first
@group(0) @binding(5) var state: texture_2d<f32>;

// uv goes from 0, 0 at the picture's top left to 1, 1 at its bottom right
fn effect(uv: vec2f) -> vec4f {
    let stateSize = vec2f(textureDimensions(state));
    let tiles = textureSampleLevel(state, smoothSampler, (uv * (stateSize - 2.0) + 1.0) / stateSize, 0.0);
    let flow = (textureSampleLevel(flowLayer, smoothSampler, uv, 0.0).r - 0.5) * 0.6;

    let ink = smoothstep(0.36, 0.6, tiles.r + flow);
    let paint = smoothstep(0.38, 0.6, tiles.g + flow) * ink;
    let wet = tiles.b;

    // Pigment gathers at the edge of the paint, and wet paint is darker
    let shade = 1.0 - paint * (1.0 - paint) * (0.35 + 0.65 * wet) - 0.1 * wet * paint;

    let paper = textureSampleLevel(paperLayer, smoothSampler, uv, 0.0).rgb;
    let drawn = textureSampleLevel(inkLayer, smoothSampler, uv, 0.0).rgb;
    let painted = textureSampleLevel(paintLayer, smoothSampler, uv, 0.0).rgb;
    return vec4f(mix(mix(paper, drawn, ink), painted, paint) * shade, 1.0);
}
