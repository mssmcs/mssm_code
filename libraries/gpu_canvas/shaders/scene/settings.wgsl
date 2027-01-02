// What every shader of a 3D scene gets

struct Settings {
    viewProjection: mat4x4f,
    cameraPosition: vec3f,
    shadowDistance: f32, // 0 if no shadows fall on the shapes
    lightPosition: vec3f,
    lightColor: vec3f,
    shadowViewSize: f32, // how many of the map's pixels each view is wide and high
    skyLight: f32, // how much light the sky gives, or 0 without one
    numLights: i32, // besides the one above
    flags: i32, // as in CanvasDraw3d::flags, plus 32 if the light has six views, plus 128 without smooth edges
    skyTurn: f32, // to the left, in radians
    exposure: f32, // as in CanvasDraw3d
    brightHalo: f32, // also
    haze: f32, // also
    hazeFall: f32, // also
    background: vec3f,
    windTime: f32, // as in CanvasWind
    wind: vec4f, // how far the air moved, and its speed, both in x and z
    lightViews: array<mat4x4f, 6>, // from the world to the shadow map
}

// The same as CanvasLight in canvasbackend.h
struct Light {
    position: vec3f,
    distance: f32,
    color: vec3f,
    cosOuter: f32,
    direction: vec3f,
    cosInner: f32,
}

@group(0) @binding(0) var<uniform> settings: Settings;
@group(0) @binding(1) var<storage, read> bones: array<mat4x4f>; // of every mesh in the frame
@group(0) @binding(2) var shadowMap: texture_depth_2d;
@group(0) @binding(3) var shadowSampler: sampler_comparison;
@group(0) @binding(4) var<storage, read> lights: array<Light>; // has one that isn't used if there are none
@group(0) @binding(5) var openness: texture_2d<f32>; // see CanvasOcclusion
@group(1) @binding(0) var image: texture_2d<f32>;
@group(1) @binding(1) var textureSampler: sampler;
@group(2) @binding(0) var bumps: texture_2d<f32>; // these three are the ones in CanvasMaps
@group(2) @binding(1) var roughnessMap: texture_2d<f32>;
@group(2) @binding(2) var metalMap: texture_2d<f32>;
@group(2) @binding(3) var layer1: texture_2d<f32>; // also, and only used if there are layers
@group(2) @binding(4) var layer2: texture_2d<f32>;
@group(2) @binding(5) var layer3: texture_2d<f32>;
@group(3) @binding(0) var sky: texture_2d<f32>;
@group(3) @binding(1) var blurredSkies: texture_2d<f32>;

struct Vertex {
    @builtin(position) @invariant position: vec4f, // halos are drawn at the same depth again
    @location(0) worldPosition: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
    @location(3) color: vec4f,
    @location(4) @interpolate(flat) glows: vec3f, // 1 if light doesn't change the color, how strong the halo is, and fade as in CanvasInstance
    @location(5) @interpolate(flat) material: vec3f, // roughness, metal and cutOut, as in CanvasInstance
    @location(6) layers: vec3f, // how much there is of each, if there are any
    @location(7) @interpolate(flat) cardRadius: f32, // 0 for everything that isn't a card with flat pictures
}

// Returns zero for a vector with no direction, instead of dividing by zero
fn direction(v: vec3f) -> vec3f {
    return v / max(length(v), 1e-15);
}
