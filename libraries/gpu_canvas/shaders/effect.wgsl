// Goes after the code of a program's own effect, so that the lines in messages are the program's

@group(2) @binding(0) var<uniform> mssm_canvasSize: vec2f;

struct mssm_Vertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn mssm_vertexMain(@location(0) position: vec2f, @location(1) uv: vec2f) -> mssm_Vertex {
    let scaled = position / mssm_canvasSize * 2.0 - 1.0;
    return mssm_Vertex(vec4f(scaled.x, -scaled.y, 0.0, 1.0), uv);
}

@fragment
fn mssm_overMain(vertex: mssm_Vertex) -> @location(0) vec4f {
    return effect(vertex.uv);
}

// The blending multiplies by twice as much, because a color can only be up to 1
@fragment
fn mssm_lightMain(vertex: mssm_Vertex) -> @location(0) vec4f {
    return vec4f(effect(vertex.uv).rgb * 0.5, 1.0);
}
