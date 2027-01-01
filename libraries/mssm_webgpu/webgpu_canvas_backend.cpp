#include "webgpu_canvas_backend.h"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <optional>
#include <regex>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

namespace mssm {

namespace {


constexpr WGPUTextureFormat DepthFormat = WGPUTextureFormat_Depth32Float;

const char* const ShaderCode2d = R"(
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
)";

// Goes after the code of an effect, so that the lines in messages are the program's own
const char* const EffectShaderCode = R"(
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
)";

const char* const ShaderCode3d = R"(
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
    @location(4) @interpolate(flat) glows: vec2f, // 1 if light doesn't change the color, and how strong the halo is
    @location(5) @interpolate(flat) material: vec3f, // roughness, metal and cutOut, as in CanvasInstance
    @location(6) layers: vec3f, // how much there is of each, if there are any
}

// Returns zero for a vector with no direction, instead of dividing by zero
fn direction(v: vec3f) -> vec3f {
    return v / max(length(v), 1e-15);
}

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
    @location(3) color: vec4f,
}

// The same as CanvasInstance in canvasbackend.h
struct Instance {
    @location(6) model0: vec4f, // the columns of the matrix
    @location(7) model1: vec4f,
    @location(8) model2: vec4f,
    @location(9) model3: vec4f,
    @location(10) tint: vec4f,
    @location(11) glows: vec2f, // glows and halo
    @location(12) firstBone: u32, // of a mesh with bones
    @location(13) material: vec3f, // roughness, metal and cutOut
}

fn modelMatrix(instance: Instance) -> mat4x4f {
    return mat4x4f(instance.model0, instance.model1, instance.model2, instance.model3);
}

fn transform(input: VertexInput, instance: Instance, model: mat4x4f) -> Vertex {
    let worldPosition = model * vec4f(input.position, 1.0);

    // This keeps normals at a right angle to the surface when the model is stretched. It is
    // the inverse transpose of the model matrix, times its determinant.
    let x = model[0].xyz;
    let y = model[1].xyz;
    let z = model[2].xyz;
    let normalMatrix = mat3x3f(cross(y, z), cross(z, x), cross(x, y));
    let mirrored = dot(x, cross(y, z)) < 0.0;
    let worldNormal = direction(normalMatrix * input.normal) * select(1.0, -1.0, mirrored);

    let color = select(input.color, vec4f(1.0, 1.0, 1.0, input.color.a), (settings.flags & 256) != 0);
    return Vertex(settings.viewProjection * worldPosition, worldPosition.xyz, worldNormal, input.uv, color * instance.tint, instance.glows, instance.material, input.color.rgb);
}

@vertex
fn vertexMain(input: VertexInput, instance: Instance) -> Vertex {
    return transform(input, instance, modelMatrix(instance));
}

// For a mesh that bends. Each vertex has a matrix made from the bones that it belongs to.
fn bentMatrix(instance: Instance, boneNumbers: vec4u, weights: vec4f) -> mat4x4f {
    let first = instance.firstBone;
    let bent = weights.x * bones[first + boneNumbers.x] + weights.y * bones[first + boneNumbers.y]
             + weights.z * bones[first + boneNumbers.z] + weights.w * bones[first + boneNumbers.w];
    return modelMatrix(instance) * bent;
}

@vertex
fn skinnedVertexMain(input: VertexInput, instance: Instance, @location(4) boneNumbers: vec4u, @location(5) weights: vec4f) -> Vertex {
    return transform(input, instance, bentMatrix(instance, boneNumbers, weights));
}

// These draw what the light sees, with its view as viewProjection. They only need the depth.
fn placeIn(model: mat4x4f, input: VertexInput) -> vec4f {
    return settings.viewProjection * model * vec4f(input.position, 1.0);
}

@vertex
fn shadowVertexMain(input: VertexInput, instance: Instance) -> @builtin(position) vec4f {
    return placeIn(modelMatrix(instance), input);
}

@vertex
fn skinnedShadowVertexMain(input: VertexInput, instance: Instance, @location(4) boneNumbers: vec4u, @location(5) weights: vec4f) -> @builtin(position) vec4f {
    return placeIn(bentMatrix(instance, boneNumbers, weights), input);
}

// The same for cut-outs, which also need to know what is there
struct CutOutVertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(flat) cutOut: f32,
}

@vertex
fn cutOutShadowVertexMain(input: VertexInput, instance: Instance) -> CutOutVertex {
    return CutOutVertex(placeIn(modelMatrix(instance), input), input.uv, instance.material.z);
}

@vertex
fn skinnedCutOutShadowVertexMain(input: VertexInput, instance: Instance, @location(4) boneNumbers: vec4u, @location(5) weights: vec4f) -> CutOutVertex {
    return CutOutVertex(placeIn(bentMatrix(instance, boneNumbers, weights), input), input.uv, instance.material.z);
}

// How much of a pixel something with this alpha covers, if only what is at least as opaque as cutOut
// is there. It's 0 or 1 everywhere but at the edges, which are about as wide as a pixel.
//
// The smaller copies of a picture have the average alpha, so thin leaves would disappear in the
// distance. Making it larger there helps.
fn covered(alpha: f32, uv: vec2f, cutOut: f32) -> f32 {
    let size = vec2f(textureDimensions(image));
    let across = dpdx(uv) * size;
    let down = dpdy(uv) * size;
    let copy = max(0.5 * log2(max(max(dot(across, across), dot(down, down)), 1e-9)), 0.0);
    let larger = alpha * (1.0 + 0.25 * copy);
    return clamp((larger - cutOut) / max(fwidth(larger), 1e-4) + 0.5, 0.0, 1.0);
}

@fragment
fn cutOutShadowMain(vertex: CutOutVertex) {
    if (covered(textureSample(image, textureSampler, vertex.uv).a, vertex.uv, vertex.cutOut) < 0.5) {
        discard;
    }
}

// Which of the light's six views has a point. See CanvasShadows in canvasbackend.h.
fn lightViewOf(fromLight: vec3f) -> i32 {
    let size = abs(fromLight);
    if (size.x >= size.y && size.x >= size.z) {
        return select(1, 0, fromLight.x > 0.0);
    }
    if (size.y >= size.z) {
        return select(3, 2, fromLight.y > 0.0);
    }
    return select(5, 4, fromLight.z > 0.0);
}

// How much of the light reaches a point in one of its views, from 0 to 1
fn lightInView(view: i32, position: vec3f, normal: vec3f, toLight: vec3f) -> f32 {
    let lightView = settings.lightViews[view];
    let forward = vec3f(lightView[0].w, lightView[1].w, lightView[2].w); // where the view looks

    // How far apart the map's pixels are at the point. The view's width is in what the first row has
    // across that direction.
    let widthPerUnit = length(cross(vec3f(lightView[0].x, lightView[1].x, lightView[2].x), forward));
    let pixelSize = 2.0 / (widthPerUnit * settings.shadowViewSize) * (lightView * vec4f(position, 1.0)).w;

    // The lookups are up to 3 of the map's pixels away, where the surface itself can be nearer to
    // the light. So this uses a point far enough above the surface that it can't be in its shadow.
    let slope = length(cross(normal, forward));
    let above = position + pixelSize * (3.0 * slope * normal + 0.5 * toLight);

    let inLight = lightView * vec4f(above, 1.0);
    let place = inLight.xyz / inLight.w;
    let toEdge = 1.0 - max(abs(place.x), abs(place.y));
    if (inLight.w <= 0.0 || toEdge <= 0.0 || place.z <= 0.0) {
        return 1.0; // the map doesn't have it
    }

    // The average of 9 lookups makes the edges soft
    let inView = vec2f(0.5 + 0.5 * place.x, 0.5 - 0.5 * place.y);
    let pixel = 1.0 / vec2f(textureDimensions(shadowMap));
    let uv = (vec2f(f32(view % 3), f32(view / 3)) + inView) * settings.shadowViewSize * pixel;
    var sum = 0.0;
    for (var y = -1; y <= 1; y++) {
        for (var x = -1; x <= 1; x++) {
            sum += textureSampleCompareLevel(shadowMap, shadowSampler, uv + vec2f(f32(x), f32(y)) * pixel, place.z);
        }
    }
    return sum / 9.0;
}

// How far a point is from the edge of one of the light's views. It's 1 in the middle, and negative
// outside.
fn toEdgeOfView(view: i32, position: vec3f) -> f32 {
    let inLight = settings.lightViews[view] * vec4f(position, 1.0);
    return select(-1.0, 1.0 - max(abs(inLight.x), abs(inLight.y)) / inLight.w, inLight.w > 0.0);
}

// How much of the light reaches a point, from 0 to 1. The Vulkan shader does the same.
fn lightAt(position: vec3f, normal: vec3f, toLight: vec3f) -> f32 {
    if (settings.shadowDistance <= 0.0) {
        return 1.0;
    }
    // Shadows fade out where they end
    let farAway = length(position - settings.cameraPosition) / settings.shadowDistance;
    var strength = clamp((1.0 - farAway) * 10.0, 0.0, 1.0);
    if (strength <= 0.0) {
        return 1.0;
    }

    var light: f32;
    if ((settings.flags & 32) != 0) {
        light = lightInView(lightViewOf(-toLight), position, normal, toLight); // another view follows at the edge
    } else {
        // The first view that has the point is the sharpest one. The lookups need some pixels around
        // the point, so it can't be right at the edge.
        var view = 0;
        var toEdge = toEdgeOfView(0, position);
        while (view < 2 && toEdge < 0.02) {
            view++;
            toEdge = toEdgeOfView(view, position);
        }
        light = lightInView(view, position, normal, toLight);
        if (view == 2) {
            strength *= clamp(toEdge * 20.0, 0.0, 1.0);
        } else if (toEdge < 0.12) {
            light = mix(lightInView(view + 1, position, normal, toLight), light, (toEdge - 0.02) * 10.0);
        }
    }
    return mix(1.0, light, strength);
}

// What a point of a surface does with light
struct Surface {
    position: vec3f,
    normal: vec3f,
    toCamera: vec3f,
    color: vec3f,   // of the light that it scatters
    shine: vec3f,   // how much it reflects when it's seen from the front
    roughness: f32, // negative without a material
}

// How much of a light the surface sends to the camera, if nothing is between them. The Vulkan
// shader does the same.
fn reflected(surface: Surface, toLight: vec3f) -> vec3f {
    let facing = dot(surface.normal, toLight);
    if (facing <= 0.0) {
        return vec3f(0.0);
    }
    if (surface.roughness < 0.0) {
        let shine = pow(max(dot(surface.toCamera, reflect(-toLight, surface.normal)), 0.0), 32.0);
        return surface.color * (0.7 * facing + shine);
    }

    // The usual formulas for materials: GGX, with Smith's shadowing and Schlick's Fresnel
    let halfway = direction(toLight + surface.toCamera);
    let toViewer = max(dot(surface.normal, surface.toCamera), 0.001);
    let tilt = max(dot(surface.normal, halfway), 0.0);
    let a = surface.roughness * surface.roughness;
    let a2 = a * a;
    let spread = tilt * tilt * (a2 - 1.0) + 1.0;
    let highlight = a2 / (spread * spread); // times pi
    let visible = 0.5 / (facing * sqrt(toViewer * toViewer * (1.0 - a2) + a2) + toViewer * sqrt(facing * facing * (1.0 - a2) + a2));
    let fresnel = surface.shine + (1.0 - surface.shine) * pow(1.0 - max(dot(surface.toCamera, halfway), 0.0), 5.0);
    return 0.7 * facing * (surface.color + highlight * visible * fresnel);
}

const Pi = 3.14159265;

// Where the sky's picture has a direction. The Vulkan shader does the same for all of the sky.
fn placeInSky(toward: vec3f) -> vec2f {
    let across = atan2(toward.x, 1e-20 - toward.z); // never of 0 and 0
    return vec2f(0.5 + (across + settings.skyTurn) / (2.0 * Pi), atan2(length(toward.xz), toward.y + 1e-20) / Pi);
}

// change: how far the direction turns from one pixel of the screen to the next, in radians
fn sharpSky(toward: vec3f, change: f32) -> vec3f {
    let height = f32(textureDimensions(sky).y);
    let copy = clamp(log2(max(change, 1e-9) * height / Pi), 0.0, f32(textureNumLevels(sky) - 1));
    var place = placeInSky(toward);
    let edge = min(0.5 * exp2(ceil(copy)) / height, 0.5); // the picture only repeats to the sides
    place.y = clamp(place.y, edge, 1.0 - edge);
    return textureSampleLevel(sky, textureSampler, place, copy).rgb;
}

// One of the blurred copies, from 0 to 6. See NumBlurredSkies in canvasbackend.h.
fn blurredCopy(place: vec2f, number: f32) -> vec3f {
    let size = vec2f(textureDimensions(blurredSkies));
    let height = size.y / 7.0; // of each
    let down = clamp(place.y * height, 0.5, height - 0.5); // so it doesn't mix with the next one
    return textureSampleLevel(blurredSkies, textureSampler, vec2f(place.x, (number * height + down) / size.y), 0.0).rgb;
}

fn blurredSky(toward: vec3f, roughness: f32) -> vec3f {
    let place = placeInSky(toward);
    let number = clamp(2.0 * log2(roughness / 0.125), 0.0, 6.0);
    let first = floor(number);
    return mix(blurredCopy(place, first), blurredCopy(place, min(first + 1.0, 6.0)), number - first);
}

fn reflectedSky(toward: vec3f, roughness: f32, change: f32) -> vec3f {
    let sharpness = clamp(-2.0 * log2(roughness / 0.125), 0.0, 1.0);
    if (sharpness >= 1.0) {
        return sharpSky(toward, change);
    }
    let blurred = blurredSky(toward, roughness);
    if (sharpness <= 0.0) {
        return blurred;
    }
    return mix(blurred, sharpSky(toward, change), sharpness);
}

// How much a surface with a material reflects of what is around the scene. This is Karis's
// approximation for GGX. The Vulkan shader does the same.
fn amountReflected(surface: Surface) -> vec3f {
    let toViewer = max(dot(surface.normal, surface.toCamera), 0.0);
    let r = surface.roughness * vec4f(-1.0, -0.0275, -0.572, 0.022) + vec4f(1.0, 0.0425, 1.04, -0.04);
    let edge = min(r.x * r.x, exp2(-9.28 * toViewer)) * r.x + r.y;
    return surface.shine * (r.z - 1.04 * edge) + r.w + 1.04 * edge;
}

// What there is to reflect without a sky: a bright horizon, a sky that is
// less bright and a dark ground. Metal would be almost black without it. The Vulkan shader does the same.
fn surroundings(toward: vec3f, roughness: f32) -> f32 {
    let up = toward.y;
    let above = mix(0.95, 0.5, max(up, 0.0));
    let blur = mix(0.04, 1.0, roughness);
    return mix(0.15, above, smoothstep(-blur, blur, up));
}

// The light from CanvasFrame::lights. The Vulkan shader does the same.
fn otherLights(surface: Surface) -> vec3f {
    var sum = vec3f(0.0);
    for (var i = 0; i < settings.numLights; i++) {
        let light = lights[i];
        let path = (light.position - surface.position) / light.distance;
        let fade = 1.0 - dot(path, path);
        if (fade <= 0.0) {
            continue; // too far away
        }
        let toLight = direction(path);
        let cone = smoothstep(light.cosOuter, light.cosInner, dot(-toLight, light.direction));
        sum += light.color * (fade * fade * cone) * reflected(surface, toLight);
    }
    return sum;
}

// The normal of a surface with bumps. The Vulkan shader does the same.
//
// The bumps' picture says how far to lean to its right and to its top. How the position and uv change
// from one pixel to the next tells where those are, so meshes don't need to have them.
fn withBumps(normal: vec3f, position: vec3f, uv: vec2f) -> vec3f {
    let bump = textureSample(bumps, textureSampler, uv).xyz * 2.0 - 1.0;
    let uvX = dpdx(uv);
    let uvY = dpdy(uv);
    let acrossX = cross(dpdy(position), normal);
    let acrossY = cross(normal, dpdx(position));
    let side = sign(dot(dpdx(position), acrossX)); // -1 if the screen's y goes down
    let right = side * (acrossX * uvX.x + acrossY * uvY.x);
    let down = side * (acrossX * uvX.y + acrossY * uvY.y);
    let size = max(max(length(right), length(down)), 1e-15);
    return direction((bump.x * right - bump.y * down) / size + bump.z * normal);
}

// How much light gets to this pixel. The picture is half as large as the target.
fn howOpen(pixel: vec2f) -> f32 {
    let size = vec2f(textureDimensions(openness));
    // The sampler would mix the edges with the other side of the picture
    let place = clamp(0.5 * pixel, vec2f(0.5), size - 0.5);
    return textureSampleLevel(openness, textureSampler, place / size, 0.0).r;
}

// The color to show for this much light. See CanvasDraw3d::exposure. The Vulkan shader does the same.
//
// Most colors stay as they are. The brightest ones share what is left up to 1, and very bright ones
// slowly turn white. This is close to the formula called Khronos PBR Neutral.
fn exposed(light: vec3f) -> vec3f {
    if (settings.exposure <= 0.0) {
        return light;
    }
    const Start = 0.76; // colors up to here don't change
    const Room = 1.0 - Start;
    let color = light * settings.exposure;
    let brightness = max(color.r, max(color.g, color.b));
    if (brightness <= Start) {
        return color;
    }
    let shown = 1.0 - Room * Room / (brightness - Start + Room);
    let white = 1.0 - 1.0 / (0.15 * (brightness - shown) + 1.0);
    return mix(color * (shown / brightness), vec3f(shown), white);
}

// How much of what is at this place still shows through the haze. See CanvasDraw3d::haze.
fn throughHaze(position: vec3f) -> f32 {
    if (settings.haze <= 0.0) {
        return 1.0;
    }
    let path = position - settings.cameraPosition;

    // The average along the path. The limit keeps it from getting too large for a number far below 0.
    let start = exp(min(-settings.hazeFall * settings.cameraPosition.y, 60.0));
    let end = exp(min(-settings.hazeFall * position.y, 60.0));
    let change = settings.hazeFall * path.y;
    let average = select((start - end) / change, 0.5 * (start + end), abs(change) < 0.01);
    return exp(-settings.haze * length(path) * average);
}

// What a color looks like through the haze, which has the color of the sky behind it, a little higher
// and blurred. Under the horizon, the sky's picture has the ground, so there it's the color above it.
fn hazed(color: vec3f, position: vec3f) -> vec3f {
    let through = throughHaze(position);
    if (through >= 1.0) {
        return color;
    }
    var haze = settings.background;
    if ((settings.flags & 8) != 0) {
        let toward = direction(position - settings.cameraPosition);
        haze = exposed(sharpSky(direction(vec3f(toward.x, max(toward.y, 0.0) + 0.12, toward.z)), 0.15));
    }
    return mix(haze, color, through);
}

// Where to read the pictures on the ground. Each is mixed with a larger copy of itself, so that the
// repeats are harder to see.
struct GroundPlace {
    uv: vec2f,
    uvX: vec2f, // how it changes from one pixel to the next
    uvY: vec2f,
    far: f32, // how much there is of the larger copy
}

// Most ground only has one or two of the pictures, and it's faster not to read the others
fn layerAt(picture: texture_2d<f32>, place: GroundPlace, amount: f32) -> vec3f {
    if (amount < 0.001) {
        return vec3f(0.0);
    }
    const Larger = 0.137;
    let small = textureSampleGrad(picture, textureSampler, place.uv, place.uvX, place.uvY).rgb;
    let large = textureSampleGrad(picture, textureSampler, place.uv * Larger, place.uvX * Larger, place.uvY * Larger).rgb;
    return mix(small, large, place.far);
}

// The color of ground with several pictures. See SurfaceMaps::layers.
fn blendedLayers(vertex: Vertex) -> vec3f {
    // Where a picture is small, there is more of the larger copy. This is how many copies of it would
    // fit between the camera and here.
    let uvX = dpdx(vertex.uv);
    let copies = length(vertex.worldPosition - settings.cameraPosition) * length(uvX) / max(length(dpdx(vertex.worldPosition)), 1e-15);
    let place = GroundPlace(vertex.uv, uvX, dpdy(vertex.uv), 0.25 + 0.5 * smoothstep(4.0, 32.0, copies));

    let amounts = vec4f(max(1.0 - dot(vertex.layers, vec3f(1.0)), 0.0), vertex.layers);
    let colors = mat4x3f(layerAt(image, place, amounts.x), layerAt(layer1, place, amounts.y),
                         layerAt(layer2, place, amounts.z), layerAt(layer3, place, amounts.w));

    // The brighter parts of a picture are higher, and only what is close to the highest shows. Where a
    // picture starts, its brightness counts less, so that a bright one doesn't start with a hard edge.
    let heights = amounts + 0.2 * (vec3f(1.0) * colors) * smoothstep(vec4f(0.0), vec4f(0.2), amounts);
    let highest = max(max(heights.x, heights.y), max(heights.z, heights.w));
    let shown = max(heights - highest + 0.2, vec4f(0.0));
    return colors * (shown / dot(shown, vec4f(1.0)));
}

// The color of a surface before there is any light on it
fn paintAt(vertex: Vertex) -> vec4f {
    if ((settings.flags & 256) != 0) {
        return vertex.color * vec4f(blendedLayers(vertex), 1.0);
    }
    return vertex.color * textureSample(image, textureSampler, vertex.uv);
}

struct Pixel {
    light: vec3f,
    alpha: f32,
    isExposed: bool, // glowing shapes only have a color
}

fn trianglePixel(vertex: Vertex) -> Pixel {
    let color = paintAt(vertex);
    let flatNormal = direction(vertex.normal);
    var normal = flatNormal;
    var material = vertex.material;
    if ((settings.flags & 1) != 0) {
        normal = withBumps(flatNormal, vertex.worldPosition, vertex.uv);
    }
    if ((settings.flags & 2) != 0) {
        material.x *= textureSample(roughnessMap, textureSampler, vertex.uv).g;
    }
    if ((settings.flags & 4) != 0) {
        material.y *= textureSample(metalMap, textureSampler, vertex.uv).b;
    }
    // The changes from pixel to pixel are only known before the code depends on the pixel
    let toCamera = direction(settings.cameraPosition - vertex.worldPosition);
    let isSky = (settings.flags & 16) != 0;
    let toward = select(reflect(-toCamera, normal), -toCamera, isSky);
    let change = max(length(dpdx(toward)), length(dpdy(toward)));
    if (isSky) {
        return Pixel(sharpSky(toward, change), 1.0, true);
    }
    if (vertex.glows.x != 0.0) {
        return Pixel(color.rgb, color.a, false);
    }

    var surface: Surface;
    surface.position = vertex.worldPosition;
    surface.normal = normal;
    surface.toCamera = toCamera;
    surface.color = color.rgb;
    surface.roughness = material.x;
    if (surface.roughness >= 0.0) {
        let metal = material.y;
        surface.roughness = max(surface.roughness, 0.08); // otherwise the reflection of a light is too small to see
        surface.color = color.rgb * (1.0 - metal);
        surface.shine = mix(vec3f(0.04), color.rgb, metal);
    }

    // The Vulkan shaders do the same, so a program looks the same with both
    let toLight = direction(settings.lightPosition - surface.position);
    var direct = reflected(surface, toLight);
    if (any(direct > vec3f(0.0))) {
        direct *= lightAt(surface.position, flatNormal, toLight);
    }
    else if (vertex.material.z > 0.0) {
        // Some of the light on the back of a leaf comes through
        direct = 0.35 * max(-dot(normal, toLight), 0.0) * surface.color * lightAt(surface.position, -flatNormal, toLight);
    }
    var ambient = 0.1 * surface.color;
    var skyLight = vec3f(0.0); // the program's light doesn't change this
    if (settings.skyLight > 0.0) {
        // The blurriest copy is the average light that comes to a surface that faces each direction
        skyLight = settings.skyLight * surface.color * blurredCopy(placeInSky(normal), 6.0);
    }
    if (surface.roughness >= 0.0) {
        let amount = amountReflected(surface);
        if ((settings.flags & 8) != 0) {
            skyLight += amount * reflectedSky(toward, surface.roughness, change);
        }
        else {
            ambient += amount * surroundings(toward, surface.roughness);
        }
    }
    var lights = otherLights(surface);
    if ((settings.flags & 64) != 0) {
        let open = howOpen(vertex.position.xy);
        ambient *= open;
        skyLight *= open;
        direct *= mix(1.0, open, 0.35);
        lights *= mix(1.0, open, 0.35);
    }
    return Pixel(settings.lightColor * (ambient + direct) + skyLight + lights, color.a, true);
}

fn shown(pixel: Pixel, position: vec3f) -> vec4f {
    return vec4f(hazed(select(pixel.light, exposed(pixel.light), pixel.isExposed), position), pixel.alpha);
}

@fragment
fn triangleMain(vertex: Vertex) -> @location(0) vec4f {
    return shown(trianglePixel(vertex), vertex.worldPosition);
}

// How much brighter than white this is, for its halo. It starts a little above white, because a white
// surface in full light can be a little brighter than 1. What is only slightly above that has a weak one,
// so a bright part of the sky doesn't make everything pale. A sun can be thousands of times as bright,
// but its halo shouldn't fill the whole screen. The Vulkan shader does the same.
fn aboveWhite(light: vec3f) -> vec3f {
    let color = light * select(1.0, settings.exposure, settings.exposure > 0.0);
    let brightness = max(color.r, max(color.g, color.b));
    const Start = 1.2;
    const Most = 8.0;
    if (brightness <= Start) {
        return vec3f(0.0);
    }
    let above = brightness - Start;
    let amount = above * above / (above + 1.0);
    return color * (settings.brightHalo * amount * Most / ((amount + Most) * brightness));
}

fn brightPart(pixel: Pixel, position: vec3f) -> vec3f {
    return select(vec3f(0.0), aboveWhite(pixel.light), pixel.isExposed) * throughHaze(position);
}

struct TwoColors {
    @location(0) color: vec4f,
    @location(1) bright: vec4f,
}

// Also draws what the halos of bright spots are made from
@fragment
fn brightTriangleMain(vertex: Vertex) -> TwoColors {
    let pixel = trianglePixel(vertex);
    let bright = brightPart(pixel, vertex.worldPosition);
    return TwoColors(shown(pixel, vertex.worldPosition), vec4f(bright, pixel.alpha));
}

// The side of a cut-out that is seen. On its back, the normal is mirrored at the triangle. That turns a
// normal at a right angle to the triangle around, and one along it stays the same. Grass often has those,
// because it looks best with the same light as the ground.
fn seenSide(vertex: Vertex) -> Vertex {
    var seen = vertex;
    let across = direction(cross(dpdx(vertex.worldPosition), dpdy(vertex.worldPosition)));
    let toFront = across * sign(dot(across, settings.cameraPosition - vertex.worldPosition));
    seen.normal -= 2.0 * min(dot(vertex.normal, toFront), 0.0) * toFront;
    return seen;
}

// With smooth edges, the alpha says how many of a pixel's samples there are
fn cutPixel(pixel: Pixel, vertex: Vertex) -> f32 {
    let alpha = covered(pixel.alpha, vertex.uv, vertex.material.z);
    if (alpha < select(0.01, 0.5, (settings.flags & 128) != 0)) {
        discard;
    }
    return alpha;
}

@fragment
fn cutOutMain(vertex: Vertex) -> @location(0) vec4f {
    let pixel = trianglePixel(seenSide(vertex));
    let alpha = cutPixel(pixel, vertex);
    return vec4f(shown(pixel, vertex.worldPosition).rgb, alpha);
}

@fragment
fn brightCutOutMain(vertex: Vertex) -> TwoColors {
    let pixel = trianglePixel(seenSide(vertex));
    let alpha = cutPixel(pixel, vertex);
    let bright = brightPart(pixel, vertex.worldPosition);
    return TwoColors(vec4f(shown(pixel, vertex.worldPosition).rgb, alpha), vec4f(bright, 1.0));
}

// Draws what the halos are made from. Dark colors have much weaker ones, because they don't look
// like a light. The alpha says how much of a pixel is something with a halo. The Vulkan shader does the same.
@fragment
fn haloMain(vertex: Vertex) -> @location(0) vec4f {
    let color = paintAt(vertex);
    let isThere = covered(color.a, vertex.uv, vertex.material.z);
    if (vertex.glows.y <= 0.0) {
        return vec4f(0.0); // a copy of the same mesh without a halo
    }
    let brightness = max(color.r, max(color.g, color.b));
    let alpha = select(color.a, isThere, vertex.material.z > 0.0);
    return vec4f(color.rgb * (brightness * brightness * vertex.glows.y * throughHaze(vertex.worldPosition)), alpha);
}

// Lines are a tiny bit closer, so they show on top of the surfaces they are drawn on
@vertex
fn lineVertexMain(input: VertexInput, instance: Instance) -> Vertex {
    var vertex = transform(input, instance, modelMatrix(instance));
    vertex.position.z -= 1e-6 * vertex.position.w;
    return vertex;
}

@fragment
fn lineMain(vertex: Vertex) -> @location(0) vec4f {
    return vec4f(hazed(vertex.color.rgb, vertex.worldPosition), vertex.color.a);
}
)";

// Fills a texture with a copy of a larger one
const char* const CopyShaderCode = R"(
@group(0) @binding(0) var image: texture_2d<f32>;
@group(0) @binding(1) var textureSampler: sampler;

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

@fragment
fn copyMain(vertex: Vertex) -> @location(0) vec4f {
    let average = textureSample(image, textureSampler, vertex.uv);
    // What is see-through often has another color, such as black or white. It shouldn't show at the
    // edges of the rest, so the more opaque pixels count more.
    let alphas = textureGather(3, image, textureSampler, vertex.uv);
    let sum = dot(alphas, vec4f(1.0));
    if (sum <= 0.0 || all(alphas == vec4f(alphas.x))) {
        return average;
    }
    let red = dot(textureGather(0, image, textureSampler, vertex.uv), alphas);
    let green = dot(textureGather(1, image, textureSampler, vertex.uv), alphas);
    let blue = dot(textureGather(2, image, textureSampler, vertex.uv), alphas);
    return vec4f(vec3f(red, green, blue) / sum, average.a);
}

const Pi = 3.14159265;

// Makes the blurred copies of a sky. See NumBlurredSkies in canvasbackend.h. Each pixel is what a
// surface of that roughness reflects if it's seen from the front, with the GGX formula for materials.
@fragment
fn blurMain(@builtin(position) position: vec4f) -> @location(0) vec4f {
    let copy = floor(position.y / 128.0);
    let roughness = 0.125 * exp2(0.5 * copy);
    let numLookups = select(64u, 256u, copy > 5.5); // the last one looks at half of the sky
    let a2 = pow(roughness, 4.0);

    // The direction of this pixel, and two others at right angles to it
    let across = (position.x / 256.0 - 0.5) * 2.0 * Pi;
    let down = (position.y / 128.0 - copy) * Pi;
    let middle = vec3f(sin(down) * sin(across), cos(down), -sin(down) * cos(across));
    let right = vec3f(cos(across), 0.0, sin(across));
    let up = cross(right, middle);

    let height = f32(textureDimensions(image).y);
    let numCopies = f32(textureNumLevels(image));
    var sum = vec3f(0.0);
    var weights = 0.0;
    for (var i = 0u; i < numLookups; i++) {
        // The lookups are spread evenly over the directions that matter the most
        let part = (f32(i) + 0.5) / f32(numLookups);
        let around = 2.0 * Pi * f32(reverseBits(i)) / 4294967296.0;
        let tilt = sqrt((1.0 - part) / (1.0 + (a2 - 1.0) * part)); // cosine of the tilt of a tiny mirror
        let weight = 2.0 * tilt * tilt - 1.0; // cosine of the angle to what it reflects
        if (weight <= 0.0) {
            continue;
        }
        let sideways = 2.0 * tilt * sqrt(1.0 - tilt * tilt);
        let toward = weight * middle + sideways * (cos(around) * right + sin(around) * up);

        // Each lookup is the average of its part of the picture, which is larger where there are fewer
        let spread = tilt * tilt * (a2 - 1.0) + 1.0;
        let size = sqrt(4.0 * Pi * spread * spread / (a2 * f32(numLookups))); // in radians
        let smaller = clamp(log2(size * height / Pi) + 1.0, 0.0, numCopies - 1.0);
        let edge = min(0.5 * exp2(ceil(smaller)) / height, 0.5);
        let place = vec2f(0.5 + atan2(toward.x, 1e-20 - toward.z) / (2.0 * Pi),
                          clamp(atan2(length(toward.xz), toward.y) / Pi, edge, 1.0 - edge));
        sum += weight * textureSampleLevel(image, textureSampler, place, smaller).rgb;
        weights += weight;
    }
    return vec4f(sum / weights, 1.0);
}
)";

// Makes the halos. See numHaloSizes in canvasbackend.h. The Vulkan shaders do the same.
const char* const HaloShaderCode = R"(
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
)";

// Makes the pictures for ambient occlusion. See CanvasOcclusion in canvasbackend.h. The Vulkan shaders do the same.
const char* const OcclusionShaderCode = R"(
struct Occlusion {
    toPlace: mat4x4f,
    distance: f32,
    strength: f32,
    scale: f32,
}

@group(0) @binding(0) var depths: texture_depth_2d;
@group(0) @binding(1) var openness: texture_2d<f32>;
@group(0) @binding(2) var<uniform> occlusion: Occlusion;

// One triangle that is larger than the texture
@vertex
fn vertexMain(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
    return vec4f(f32(index & 1u) * 4.0 - 1.0, f32(index >> 1u) * 4.0 - 1.0, 0.0, 1.0);
}

fn inside(pixel: vec2i) -> vec2i {
    return clamp(pixel, vec2i(0), vec2i(textureDimensions(depths)) - 1);
}

// Where what this pixel shows is from the camera
fn placeAt(anyPixel: vec2i) -> vec3f {
    let pixel = inside(anyPixel);
    let across = (vec2f(pixel) + 0.5) / vec2f(textureDimensions(depths));
    let place = occlusion.toPlace * vec4f(across.x * 2.0 - 1.0, 1.0 - across.y * 2.0, textureLoad(depths, pixel, 0), 1.0);
    return place.xyz / place.w;
}

// How far the surface goes from one pixel to the next. At the edge of a shape, the pixel on one
// side is much farther away, so this uses the other one. The same at the edge of the picture.
// If both are too far away to matter, it returns zero, and then the pixel is all open.
fn alongSurface(pixel: vec2i, here: vec3f, step: vec2i) -> vec3f {
    let after = placeAt(pixel + step) - here;
    let before = here - placeAt(pixel - step);
    let isFirst = any(pixel - step < vec2i(0));
    let isLast = any(pixel + step >= vec2i(textureDimensions(depths)));
    let nearer = select(before, after, isFirst || (!isLast && dot(after, after) < dot(before, before)));
    return select(vec3f(0.0), nearer, length(nearer) < occlusion.distance);
}

@fragment
fn openMain(@builtin(position) position: vec4f) -> @location(0) vec4f {
    let pixel = vec2i(position.xy);
    var open = 1.0;
    if (textureLoad(depths, pixel, 0) < 1.0) { // otherwise nothing is there
        let here = placeAt(pixel);
        let across = cross(alongSurface(pixel, here, vec2i(0, 1)), alongSurface(pixel, here, vec2i(1, 0)));
        let normal = across / max(length(across), 1e-30);

        // The places are on a spiral with 5 turns, which starts at a different angle in each pixel of 4 x 4
        let away = length(here);
        let height = f32(textureDimensions(depths).y);
        let perDistance = (occlusion.toPlace * vec4f(0.0, 0.0, textureLoad(depths, pixel, 0), 1.0)).w; // 1 / how far ahead it is
        let reach = min(occlusion.scale * height * occlusion.distance * perDistance, 0.25 * height); // in pixels
        let start = f32(((pixel.x & 3) * 5 + (pixel.y & 3) * 4) & 15) * 0.3927;
        var sum = 0.0;
        for (var i = 0; i < 12; i++) {
            let part = (f32(i) + 0.5) / 12.0;
            let angle = part * 31.416 + start;
            let toPlace = placeAt(pixel + vec2i(round(reach * part * vec2f(cos(angle), sin(angle))))) - here;
            let squared = dot(toPlace, toPlace);
            let above = dot(toPlace, normal) - 0.002 * away; // depths aren't exact, so flat ground isn't quite flat
            let near = max(1.0 - squared / (occlusion.distance * occlusion.distance), 0.0);
            sum += near * max(above, 0.0) / sqrt(squared + 1e-9);
        }
        open = clamp(1.0 - occlusion.strength * sum / 12.0, 0.0, 1.0);
    }
    return vec4f(open);
}

@fragment
fn smoothMain(@builtin(position) position: vec4f) -> @location(0) vec4f {
    let pixel = vec2i(position.xy);
    let here = placeAt(pixel);
    var sum = 0.0;
    var weights = 0.0;
    for (var y = -2; y < 2; y++) {
        for (var x = -2; x < 2; x++) {
            let other = inside(pixel + vec2i(x, y));
            let weight = max(1.0 - length(placeAt(other) - here) / (0.5 * occlusion.distance), 0.001);
            sum += weight * textureLoad(openness, other, 0).r;
            weights += weight;
        }
    }
    return vec4f(sum / weights);
}
)";

constexpr WGPUTextureFormat OcclusionFormat = WGPUTextureFormat_R8Unorm;
constexpr WGPUTextureFormat BlurredSkyFormat = WGPUTextureFormat_RGBA16Float; // a sky can be brighter than white
constexpr WGPUTextureFormat HaloShapesFormat = WGPUTextureFormat_RGBA8Unorm;
constexpr WGPUTextureFormat HaloFormat = WGPUTextureFormat_RGBA16Float; // halos fade out over many pixels

// Keeps floors sharp that are seen from a low angle. More than this hardly looks better.
constexpr uint16_t MaxAnisotropy = 8;

// The same as Settings in the shader. WebGPU puts each vec3f and matrix at a multiple of 16
// bytes, and each draw's settings at a multiple of 256.
struct alignas(256) Settings3d {
    mat4x4 viewProjection;
    alignas(16) float cameraPosition[3];
    float shadowDistance;
    alignas(16) float lightPosition[3];
    alignas(16) float lightColor[3];
    float shadowViewSize;
    float skyLight;
    int32_t numLights;
    int32_t flags;
    float skyTurn;
    float exposure;
    float brightHalo;
    float haze;
    float hazeFall;
    alignas(16) float background[3];
    alignas(16) mat4x4 lightViews[6];
};
// The same as Occlusion in the shader
struct OcclusionSettings {
    mat4x4 toPlace;
    float distance;
    float strength;
    float scale;
    float unused;
};

constexpr uint64_t SettingsSize = offsetof(Settings3d, lightViews) + sizeof(Settings3d::lightViews);

WGPUStringView view(const char* text)
{
    return {text, WGPU_STRLEN};
}

// Each comment becomes a space
std::string withoutComments(const std::string& code)
{
    std::string result;
    for (size_t i = 0; i < code.size();) {
        if (code.compare(i, 2, "//") == 0) {
            i = std::min(code.find('\n', i), code.size());
            result += ' ';
        }
        else if (code.compare(i, 2, "/*") == 0) {
            int depth = 0; // these can be inside of each other
            do {
                bool starts = code.compare(i, 2, "/*") == 0;
                bool ends = code.compare(i, 2, "*/") == 0;
                depth += (starts ? 1 : 0) - (ends ? 1 : 0);
                i += starts || ends ? 2 : 1;
            } while (depth > 0 && i < code.size());
            result += ' ';
        }
        else {
            result += code[i++];
        }
    }
    return result;
}

// The highest binding of an image in an effect's code, which has no comments
int numImagesIn(const std::string& code)
{
    static const std::regex binding(R"(@group\s*\(\s*0[iu]?\s*\)\s*@binding\s*\(\s*(\d)[iu]?\s*\)|@binding\s*\(\s*(\d)[iu]?\s*\)\s*@group\s*\(\s*0[iu]?\s*\))");
    int highest = 0;
    for (std::sregex_iterator found(code.begin(), code.end(), binding), end; found != end; ++found) {
        highest = std::max(highest, std::stoi((*found)[1].matched ? (*found)[1].str() : (*found)[2].str()));
    }
    return highest;
}

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
}

// Makes WebGPU's message about a shader shorter, and plain enough for a command window
std::string shaderMistake(const std::string& name, std::string message)
{
    // It starts with the function that failed, and then "Shader '' parsing error: "
    if (size_t start = message.find("Shader "); start != std::string::npos) {
        message.erase(0, start);
        for (const std::string kind : {" parsing error: ", " validation error: "}) {
            if (size_t end = message.find(kind); end != std::string::npos && end < message.find('\n')) {
                message.erase(0, end + kind.size());
            }
        }
    }
    replaceAll(message, "\u250c\u2500 wgsl:", "--> line ");
    replaceAll(message, "\u250c\u2500 :", "--> line ");
    replaceAll(message, "\u250c\u2500", "-->");
    replaceAll(message, "\u2502", "|");
    message.erase(message.find_last_not_of(" \n") + 1);
    return "There is a mistake in the shader " + name + ": " + message;
}

// Catches the errors of the WebGPU calls from here until finish, which would only be printed otherwise
class WebGpuErrors
{
    WebGpuContext& context;
    bool           isDone{false};

    std::string pop()
    {
        struct Result {
            bool        isReady{false};
            std::string message;
        } result;
        WGPUPopErrorScopeCallbackInfo onResult{};
        onResult.mode = WGPUCallbackMode_AllowProcessEvents;
        onResult.userdata1 = &result;
        onResult.callback = [](WGPUPopErrorScopeStatus, WGPUErrorType type, WGPUStringView message, void* userdata, void*) {
            auto& popped = *static_cast<Result*>(userdata);
            popped.isReady = true;
            if (type != WGPUErrorType_NoError) {
                popped.message = toString(message);
            }
        };
        wgpuDevicePopErrorScope(context.getDevice(), onResult);
        while (!result.isReady) {
            wgpuInstanceProcessEvents(context.getInstance());
        }
        return result.message;
    }

public:
    explicit WebGpuErrors(WebGpuContext& context) : context{context}
    {
        wgpuDevicePushErrorScope(context.getDevice(), WGPUErrorFilter_Validation);
    }
    ~WebGpuErrors() { finish(); }
    WebGpuErrors(const WebGpuErrors&) = delete;
    WebGpuErrors& operator=(const WebGpuErrors&) = delete;

    // The message, if there was an error
    std::optional<std::string> finish()
    {
        if (isDone) {
            return std::nullopt;
        }
        isDone = true;
        std::string message = pop();
        return message.empty() ? std::nullopt : std::optional{message};
    }
};

} // namespace

WebGpuCanvasBackend::WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat)
    : context{context}, targetFormat{targetFormat}
{
    WGPUDevice device = context.getDevice();

    WGPUSamplerDescriptor samplerDesc{};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.maxAnisotropy = 1;
    smoothSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));
    samplerDesc.magFilter = WGPUFilterMode_Nearest;
    samplerDesc.minFilter = WGPUFilterMode_Nearest;
    sharpSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));

    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.addressModeU = WGPUAddressMode_Repeat;
    samplerDesc.addressModeV = WGPUAddressMode_Repeat;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
    samplerDesc.lodMaxClamp = 32; // the others only use the texture's own size
    samplerDesc.maxAnisotropy = MaxAnisotropy;
    repeatingSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));

    WGPUBindGroupLayoutEntry frameEntries[2]{};
    frameEntries[0].binding = 0;
    frameEntries[0].visibility = WGPUShaderStage_Vertex;
    frameEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
    frameEntries[1].binding = 1;
    frameEntries[1].visibility = WGPUShaderStage_Vertex;
    frameEntries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    frameEntries[1].buffer.minBindingSize = sizeof(CanvasEllipse);
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 2;
    layoutDesc.entries = frameEntries;
    frameLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    WGPUBindGroupLayoutEntry textureEntries[2]{};
    textureEntries[0].binding = 0;
    textureEntries[0].visibility = WGPUShaderStage_Fragment;
    textureEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
    textureEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    textureEntries[1].binding = 1;
    textureEntries[1].visibility = WGPUShaderStage_Fragment;
    textureEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    layoutDesc.entryCount = 2;
    layoutDesc.entries = textureEntries;
    textureLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    WGPUBindGroupLayoutEntry entries2d[2 * MaxCanvasTextures]{};
    for (uint32_t i = 0; i < MaxCanvasTextures; i++) {
        entries2d[i] = textureEntries[0];
        entries2d[i].binding = i;
        entries2d[MaxCanvasTextures + i] = textureEntries[1];
        entries2d[MaxCanvasTextures + i].binding = MaxCanvasTextures + i;
    }
    layoutDesc.entryCount = 2 * MaxCanvasTextures;
    layoutDesc.entries = entries2d;
    texturesLayout2d.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    const WGPUBindGroupLayout layouts[] = {frameLayout.get(), texturesLayout2d.get()};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 2;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    layout2d.reset(wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc));

    shader2d = createShader(ShaderCode2d);
    pipeline2d = createPipeline2d(TargetKind::OnlyColor);

    WGPUBufferDescriptor sizeDesc{};
    sizeDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    sizeDesc.size = 2 * sizeof(float);
    canvasSize.reset(wgpuDeviceCreateBuffer(device, &sizeDesc));

    white = createTexture(1, 1, TextureFormat::RGBA, TextureFilter::Sharp);
    updateTexture(white, {0, 0, 1, 1}, &WHITE, sizeof(Color));
}

WebGpuShader WebGpuCanvasBackend::createShader(const char* code)
{
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = view(code);
    WGPUShaderModuleDescriptor descriptor{};
    descriptor.nextInChain = &source.chain;
    return WebGpuShader{wgpuDeviceCreateShaderModule(context.getDevice(), &descriptor)};
}

WebGpuPipeline WebGpuCanvasBackend::createPipeline(std::span<const WGPUVertexBufferLayout> buffers, WGPUShaderModule shader,
                                                   WGPUPipelineLayout layout, const char* vertexFunction, const char* fragmentFunction,
                                                   WGPUPrimitiveTopology topology, TargetKind kind, bool is3d, EffectBlend blendMode, bool isHalo, bool isCutOut)
{
    WGPUBlendState blend{};
    blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha};
    blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};
    if (blendMode == EffectBlend::light) { // 2 * light * what's there
        blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_Dst, WGPUBlendFactor_Src};
        blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};
    }

    WGPUColorTargetState colorTarget{};
    colorTarget.format = isHalo ? HaloShapesFormat : targetFormat;
    colorTarget.blend = &blend;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    if (isCutOut && !isHalo) {
        // Its alpha only says how much of the pixel it covers
        colorTarget.blend = nullptr;
        colorTarget.writeMask = WGPUColorWriteMask_Red | WGPUColorWriteMask_Green | WGPUColorWriteMask_Blue;
    }

    // 2D shapes and lines leave the second one as it is
    const bool isLines = topology == WGPUPrimitiveTopology_LineList; // these have no front
    WGPUColorTargetState colorTargets[2] = {colorTarget, colorTarget};
    colorTargets[1].format = HaloFormat;
    colorTargets[1].writeMask = is3d && !isLines ? WGPUColorWriteMask_All : WGPUColorWriteMask_None;

    WGPUFragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = view(fragmentFunction);
    fragment.targetCount = kind == TargetKind::WithBright ? 2 : 1;
    fragment.targets = colorTargets;

    // 2D shapes go on top of everything before them, and don't hide anything after them
    WGPUDepthStencilState depthState{};
    depthState.format = DepthFormat;
    depthState.depthWriteEnabled = is3d && !isHalo ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    depthState.depthCompare = is3d ? WGPUCompareFunction_LessEqual : WGPUCompareFunction_Always;
    depthState.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depthState.stencilBack = depthState.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout;
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view(vertexFunction);
    descriptor.vertex.bufferCount = buffers.size();
    descriptor.vertex.buffers = buffers.data();
    descriptor.primitive.topology = topology;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = is3d && !isLines && !isCutOut ? WGPUCullMode_Back : WGPUCullMode_None;
    descriptor.depthStencil = kind != TargetKind::OnlyColor ? &depthState : nullptr;
    descriptor.multisample.count = numSamples;
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.multisample.alphaToCoverageEnabled = isCutOut && !isHalo && numSamples > 1;
    descriptor.fragment = &fragment;

    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up drawing");
    }
    return pipeline;
}

WebGpuPipeline WebGpuCanvasBackend::createPipeline2d(TargetKind kind)
{
    static_assert(sizeof(Color) == 4, "the shader reads a color as 4 bytes");

    WGPUVertexAttribute attributes[4]{};
    attributes[0].format = WGPUVertexFormat_Float32x2;
    attributes[0].offset = offsetof(CanvasVertex, x);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(CanvasVertex, u);
    attributes[1].shaderLocation = 1;
    attributes[2].format = WGPUVertexFormat_Unorm8x4;
    attributes[2].offset = offsetof(CanvasVertex, color);
    attributes[2].shaderLocation = 2;
    attributes[3].format = WGPUVertexFormat_Uint32;
    attributes[3].offset = offsetof(CanvasVertex, kind);
    attributes[3].shaderLocation = 3;

    WGPUVertexBufferLayout vertices{};
    vertices.stepMode = WGPUVertexStepMode_Vertex;
    vertices.arrayStride = sizeof(CanvasVertex);
    vertices.attributeCount = 4;
    vertices.attributes = attributes;

    return createPipeline({&vertices, 1}, shader2d.get(), layout2d.get(), "vertexMain", "fragmentMain",
                          WGPUPrimitiveTopology_TriangleList, kind, false);
}

void WebGpuCanvasBackend::prepare3d()
{
    if (pipelines3d.triangles) {
        return;
    }
    WGPUDevice device = context.getDevice();

    WGPUBindGroupLayoutEntry entries[6]{};
    entries[0].binding = 0;
    entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    entries[0].buffer.type = WGPUBufferBindingType_Uniform;
    entries[0].buffer.hasDynamicOffset = true;
    entries[0].buffer.minBindingSize = SettingsSize;
    entries[1].binding = 1;
    entries[1].visibility = WGPUShaderStage_Vertex;
    entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    entries[1].buffer.minBindingSize = sizeof(BoneMatrix);
    entries[2].binding = 2;
    entries[2].visibility = WGPUShaderStage_Fragment;
    entries[2].texture.sampleType = WGPUTextureSampleType_Depth;
    entries[2].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[3].binding = 3;
    entries[3].visibility = WGPUShaderStage_Fragment;
    entries[3].sampler.type = WGPUSamplerBindingType_Comparison;
    entries[4].binding = 4;
    entries[4].visibility = WGPUShaderStage_Fragment;
    entries[4].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    entries[4].buffer.minBindingSize = sizeof(CanvasLight);
    entries[5].binding = 5;
    entries[5].visibility = WGPUShaderStage_Fragment;
    entries[5].texture.sampleType = WGPUTextureSampleType_Float;
    entries[5].texture.viewDimension = WGPUTextureViewDimension_2D;
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 6;
    layoutDesc.entries = entries;
    settingsLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));
    layoutDesc.entryCount = 2; // the shadow map and openness can't be read before they are drawn
    casterLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    WGPUSamplerDescriptor samplerDesc{};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.maxAnisotropy = 1;
    samplerDesc.compare = WGPUCompareFunction_GreaterEqual; // nearer is larger
    shadowSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));
    createShadowMap(1, 1); // most programs don't need more

    constexpr uint32_t NumMaps = std::tuple_size_v<decltype(CanvasMaps{}.all())>;
    WGPUBindGroupLayoutEntry mapEntries[NumMaps]{};
    for (uint32_t i = 0; i < NumMaps; i++) {
        mapEntries[i].binding = i;
        mapEntries[i].visibility = WGPUShaderStage_Fragment;
        mapEntries[i].texture.sampleType = WGPUTextureSampleType_Float;
        mapEntries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    layoutDesc.entryCount = NumMaps;
    layoutDesc.entries = mapEntries;
    mapsLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    layoutDesc.entryCount = 2;
    skyLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));
    WebGpuTextureView whiteView{wgpuTextureCreateView(textures.at(white).texture.get(), nullptr)};
    noSky = createSkyBindGroup(whiteView.get(), whiteView.get()); // the shader doesn't read it
    occlusionPictures.opennessView = std::move(whiteView);        // nor this, until there is some

    const WGPUBindGroupLayout layouts[] = {settingsLayout.get(), textureLayout.get(), mapsLayout.get(), skyLayout.get()};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 4;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    layout3d.reset(wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc));

    shader3d = createShader(ShaderCode3d);
    WebGpuShader copyShader = createShader(CopyShaderCode);
    const CopySettings copies{.layouts = {textureLayout.get()}, .format = WGPUTextureFormat_RGBA8Unorm};
    copyPipeline = createCopyPipeline(copyShader.get(), "copyMain", copies);
    blurPipeline = createCopyPipeline(copyShader.get(), "blurMain", {.layouts = {textureLayout.get()}, .format = BlurredSkyFormat});
    createPipelines3d(TargetKind::WithDepth);
}

namespace {

// How the vertices and instances of 3D shapes are laid out
struct VertexBuffers3d {
    WGPUVertexAttribute    attributes[6]{};
    WGPUVertexAttribute    instanceAttributes[8]{};
    WGPUVertexBufferLayout plain[2]{};
    WGPUVertexBufferLayout skinned[2]{}; // for meshes with bones

    VertexBuffers3d()
    {
        attributes[0].format = WGPUVertexFormat_Float32x3;
        attributes[0].offset = offsetof(Vertex3dUV, pos);
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x3;
        attributes[1].offset = offsetof(Vertex3dUV, normal);
        attributes[1].shaderLocation = 1;
        attributes[2].format = WGPUVertexFormat_Float32x2;
        attributes[2].offset = offsetof(Vertex3dUV, uv);
        attributes[2].shaderLocation = 2;
        attributes[3].format = WGPUVertexFormat_Float32x4;
        attributes[3].offset = offsetof(Vertex3dUV, color);
        attributes[3].shaderLocation = 3;

        WGPUVertexBufferLayout vertices{};
        vertices.stepMode = WGPUVertexStepMode_Vertex;
        vertices.arrayStride = sizeof(Vertex3dUV);
        vertices.attributeCount = 4;
        vertices.attributes = attributes;

        // A vertex with bones starts with an ordinary one
        static_assert(offsetof(SkinnedVertex, corner) == 0);
        attributes[4].format = WGPUVertexFormat_Uint16x4;
        attributes[4].offset = offsetof(SkinnedVertex, bones);
        attributes[4].shaderLocation = 4;
        attributes[5].format = WGPUVertexFormat_Float32x4;
        attributes[5].offset = offsetof(SkinnedVertex, weights);
        attributes[5].shaderLocation = 5;

        WGPUVertexBufferLayout skinnedVertices = vertices;
        skinnedVertices.arrayStride = sizeof(SkinnedVertex);
        skinnedVertices.attributeCount = 6;

        for (uint32_t column = 0; column < 4; column++) {
            instanceAttributes[column].format = WGPUVertexFormat_Float32x4;
            instanceAttributes[column].offset = offsetof(CanvasInstance, model) + column * sizeof(vec4);
            instanceAttributes[column].shaderLocation = 6 + column;
        }
        instanceAttributes[4].format = WGPUVertexFormat_Unorm8x4;
        instanceAttributes[4].offset = offsetof(CanvasInstance, tint);
        instanceAttributes[4].shaderLocation = 10;
        static_assert(offsetof(CanvasInstance, halo) == offsetof(CanvasInstance, glows) + sizeof(float));
        instanceAttributes[5].format = WGPUVertexFormat_Float32x2;
        instanceAttributes[5].offset = offsetof(CanvasInstance, glows);
        instanceAttributes[5].shaderLocation = 11;
        instanceAttributes[6].format = WGPUVertexFormat_Uint32;
        instanceAttributes[6].offset = offsetof(CanvasInstance, firstBone);
        instanceAttributes[6].shaderLocation = 12;
        static_assert(offsetof(CanvasInstance, metal) == offsetof(CanvasInstance, roughness) + sizeof(float));
        static_assert(offsetof(CanvasInstance, cutOut) == offsetof(CanvasInstance, metal) + sizeof(float));
        instanceAttributes[7].format = WGPUVertexFormat_Float32x3;
        instanceAttributes[7].offset = offsetof(CanvasInstance, roughness);
        instanceAttributes[7].shaderLocation = 13;

        WGPUVertexBufferLayout instances{};
        instances.stepMode = WGPUVertexStepMode_Instance;
        instances.arrayStride = sizeof(CanvasInstance);
        instances.attributeCount = 8;
        instances.attributes = instanceAttributes;

        plain[0] = vertices;
        plain[1] = instances;
        skinned[0] = skinnedVertices;
        skinned[1] = instances;
    }
    VertexBuffers3d(const VertexBuffers3d&) = delete; // the layouts point to the attributes
    VertexBuffers3d& operator=(const VertexBuffers3d&) = delete;
};

} // namespace

void WebGpuCanvasBackend::createPipelines3d(TargetKind kind)
{
    const VertexBuffers3d layouts;
    const auto& buffers = layouts.plain;
    const auto& skinnedBuffers = layouts.skinned;
    const char* triangleFunction = kind == TargetKind::WithBright ? "brightTriangleMain" : "triangleMain";
    auto& pipelines = kind == TargetKind::WithBright ? brightPipelines3d : pipelines3d;
    pipelines.shapes2d = createPipeline2d(kind);
    pipelines.lines = createPipeline(buffers, shader3d.get(), layout3d.get(), "lineVertexMain", "lineMain", WGPUPrimitiveTopology_LineList, kind, true);
    pipelines.triangles = createPipeline(buffers, shader3d.get(), layout3d.get(), "vertexMain", triangleFunction, WGPUPrimitiveTopology_TriangleList, kind, true);
    pipelines.skinned = createPipeline(skinnedBuffers, shader3d.get(), layout3d.get(), "skinnedVertexMain", triangleFunction, WGPUPrimitiveTopology_TriangleList, kind, true);
    if (kind == TargetKind::WithBright) {
        return;
    }
    haloPipeline = createPipeline(buffers, shader3d.get(), layout3d.get(), "vertexMain", "haloMain", WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, true);
    skinnedHaloPipeline = createPipeline(skinnedBuffers, shader3d.get(), layout3d.get(), "skinnedVertexMain", "haloMain", WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, true);
    if (!casterPipeline) { // these don't depend on the number of samples
        // The back of a shape blocks light too, and in the shadow map, nearer is larger
        casterPipeline = createDepthPipeline(buffers, shader3d.get(), "shadowVertexMain", WGPUCullMode_None, WGPUCompareFunction_Greater);
        skinnedCasterPipeline = createDepthPipeline(skinnedBuffers, shader3d.get(), "skinnedShadowVertexMain", WGPUCullMode_None, WGPUCompareFunction_Greater);
        occluderPipeline = createDepthPipeline(buffers, shader3d.get(), "shadowVertexMain", WGPUCullMode_Back, WGPUCompareFunction_Less);
        skinnedOccluderPipeline = createDepthPipeline(skinnedBuffers, shader3d.get(), "skinnedShadowVertexMain", WGPUCullMode_Back, WGPUCompareFunction_Less);
    }
}

// Most programs have no cut-outs, so these wait until there are some
void WebGpuCanvasBackend::prepareCutOuts(const CanvasFrame& frame)
{
    auto isCutOut = [](const CanvasDraw3d& draw) { return draw.isCutOut; };
    auto isCaster = [](const CanvasCaster& caster) { return caster.cutOutTexture != NoTexture; };
    const bool hasCasters = std::ranges::any_of(frame.shadows.casters, isCaster);
    if (!hasCasters && std::ranges::none_of(frame.draws3d, isCutOut)) {
        return;
    }
    const VertexBuffers3d layouts;
    auto create = [&](CutOutPipelines::Pair& pair, const char* fragmentFunction, TargetKind kind, bool isHalo) {
        if (!pair.plain) {
            pair.plain = createPipeline(layouts.plain, shader3d.get(), layout3d.get(), "vertexMain", fragmentFunction,
                                        WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, isHalo, true);
            pair.skinned = createPipeline(layouts.skinned, shader3d.get(), layout3d.get(), "skinnedVertexMain", fragmentFunction,
                                          WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, isHalo, true);
        }
    };
    if (frame.hasBrightHalos) {
        create(cutOuts.bright, "brightCutOutMain", TargetKind::WithBright, false);
    }
    else {
        create(cutOuts.triangles, "cutOutMain", TargetKind::WithDepth, false);
    }
    if (frame.glow > 0) {
        create(cutOuts.halos, "haloMain", TargetKind::WithDepth, true);
    }

    auto createDepths = [&](CutOutPipelines::Pair& pair, WGPUCompareFunction nearer) {
        if (!pair.plain) {
            pair.plain = createDepthPipeline(layouts.plain, shader3d.get(), "cutOutShadowVertexMain", WGPUCullMode_None, nearer, "cutOutShadowMain");
            pair.skinned = createDepthPipeline(layouts.skinned, shader3d.get(), "skinnedCutOutShadowVertexMain", WGPUCullMode_None, nearer, "cutOutShadowMain");
        }
    };
    if (hasCasters) {
        createDepths(cutOuts.casters, WGPUCompareFunction_Greater);
    }
    if (frame.occlusion.distance > 0) {
        createDepths(cutOuts.occluders, WGPUCompareFunction_Less);
    }
}

void WebGpuCanvasBackend::setSmoothEdges(bool smooth)
{
    const uint32_t wanted = smooth ? 4 : 1; // WebGPU always allows both, and no others
    if (numSamples == wanted) {
        return;
    }
    numSamples = wanted;
    samples.reset();
    samplesView.reset();
    depth.reset();
    halos = {};
    addHalosPipeline.reset();
    pipeline2d = createPipeline2d(TargetKind::OnlyColor);
    for (auto& [id, effect] : effects) {
        for (auto& pipeline : effect.pipelines) {
            pipeline.reset();
        }
    }
    brightPipelines3d = {};
    cutOuts.triangles = {};
    cutOuts.bright = {};
    cutOuts.halos = {};
    if (pipelines3d.triangles) {
        createPipelines3d(TargetKind::WithDepth);
    }
}

void WebGpuCanvasBackend::createShadowMap(uint32_t width, uint32_t height)
{
    // A new one is 0 everywhere, which is as far away as possible
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {width, height, 1};
    descriptor.format = DepthFormat;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    shadowMap.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    shadowMapView.reset(wgpuTextureCreateView(shadowMap.get(), nullptr));
    shadowMapWidth = width;
    shadowMapHeight = height;
}

WebGpuPipeline WebGpuCanvasBackend::createDepthPipeline(std::span<const WGPUVertexBufferLayout> buffers, WGPUShaderModule shader, const char* vertexFunction,
                                                        WGPUCullMode hides, WGPUCompareFunction nearer, const char* fragmentFunction)
{
    const WGPUBindGroupLayout layouts[] = {casterLayout.get(), textureLayout.get()};
    WGPUPipelineLayoutDescriptor layoutDesc{};
    layoutDesc.bindGroupLayoutCount = fragmentFunction ? 2 : 1;
    layoutDesc.bindGroupLayouts = layouts;
    WebGpuPipelineLayout layout{wgpuDeviceCreatePipelineLayout(context.getDevice(), &layoutDesc)};

    WGPUDepthStencilState depthState{};
    depthState.format = DepthFormat;
    depthState.depthWriteEnabled = WGPUOptionalBool_True;
    depthState.depthCompare = nearer;
    depthState.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depthState.stencilBack = depthState.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout.get();
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view(vertexFunction);
    descriptor.vertex.bufferCount = buffers.size();
    descriptor.vertex.buffers = buffers.data();
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.cullMode = hides;
    descriptor.depthStencil = &depthState;
    descriptor.multisample.count = 1;
    descriptor.multisample.mask = 0xFFFFFFFF;
    WGPUFragmentState fragment{};
    if (fragmentFunction) {
        fragment.module = shader;
        fragment.entryPoint = view(fragmentFunction);
        descriptor.fragment = &fragment;
    }
    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up depths for 3D");
    }
    return pipeline;
}

WebGpuPipeline WebGpuCanvasBackend::createCopyPipeline(WGPUShaderModule shader, const char* fragmentFunction, const CopySettings& settings)
{
    WGPUPipelineLayoutDescriptor layoutDesc{};
    layoutDesc.bindGroupLayoutCount = settings.layouts.size();
    layoutDesc.bindGroupLayouts = settings.layouts.data();
    WebGpuPipelineLayout layout{wgpuDeviceCreatePipelineLayout(context.getDevice(), &layoutDesc)};

    WGPUBlendState blend{};
    blend.color = {WGPUBlendOperation_Add, settings.colorFactor, WGPUBlendFactor_One};
    blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};

    WGPUColorTargetState colorTarget{};
    colorTarget.format = settings.format;
    colorTarget.blend = settings.adds ? &blend : nullptr;
    colorTarget.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = view(fragmentFunction);
    fragment.targetCount = 1;
    fragment.targets = &colorTarget;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout.get();
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view("vertexMain");
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.multisample.count = settings.numSamples;
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.fragment = &fragment;
    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up textures for 3D");
    }
    return pipeline;
}

void WebGpuCanvasBackend::setNextIds(const NextIds& ids)
{
    nextTextureId = ids.texture;
    nextMeshId = ids.mesh;
    nextEffectId = ids.effect;
}

void WebGpuCanvasBackend::setTarget(WGPUTextureView view, uint32_t width, uint32_t height)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
}

WebGpuBindGroup WebGpuCanvasBackend::createTextureBindGroup(WGPUTextureView view, WGPUSampler sampler)
{
    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].textureView = view;
    entries[1].binding = 1;
    entries[1].sampler = sampler;
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = textureLayout.get();
    descriptor.entryCount = 2;
    descriptor.entries = entries;
    return WebGpuBindGroup{wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor)};
}

TextureId WebGpuCanvasBackend::createTexture(int width, int height, TextureFormat format, TextureFilter filter)
{
    WGPULimits limits{};
    wgpuDeviceGetLimits(context.getDevice(), &limits);
    int maxSize = static_cast<int>(limits.maxTextureDimension2D);
    if (width > maxSize || height > maxSize) {
        throw std::runtime_error("WebGPU: an image can be at most " + std::to_string(maxSize) + " pixels wide and high");
    }

    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    switch (format) {
    case TextureFormat::Alpha: descriptor.format = WGPUTextureFormat_R8Unorm; break;
    case TextureFormat::RGBA: descriptor.format = WGPUTextureFormat_RGBA8Unorm; break;
    case TextureFormat::Bright: descriptor.format = WGPUTextureFormat_RGB9E5Ufloat; break;
    }
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    if (format == TextureFormat::RGBA) {
        descriptor.usage |= WGPUTextureUsage_RenderAttachment; // for the smaller copies
    }
    if (format != TextureFormat::Alpha) {
        descriptor.mipLevelCount = numTextureSizes(descriptor.size.width, descriptor.size.height);
    }

    Texture texture;
    texture.format = format;
    texture.numSizes = descriptor.mipLevelCount;
    texture.texture.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    WebGpuTextureView textureView{wgpuTextureCreateView(texture.texture.get(), nullptr)};

    texture.isSharp = filter == TextureFilter::Sharp;
    if (format != TextureFormat::Alpha) {
        texture.repeatingBindGroup = createTextureBindGroup(textureView.get(), repeatingSampler.get());
    }

    textures.emplace(nextTextureId, std::move(texture));
    return nextTextureId++;
}

void WebGpuCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    textures.at(id).hasOldCopies = textures.at(id).format == TextureFormat::RGBA;
    updateSmallerCopy(id, 0, rect, pixels, bytesPerRow);
}

void WebGpuCanvasBackend::updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    auto& texture = textures.at(id);
    texture.hasOldBlur = true;
    int bytesPerPixel = texture.format == TextureFormat::Alpha ? 1 : 4;

    WGPUTexelCopyTextureInfo destination{};
    destination.texture = texture.texture.get();
    destination.mipLevel = static_cast<uint32_t>(copy);
    destination.origin = {static_cast<uint32_t>(rect.x), static_cast<uint32_t>(rect.y), 0};
    destination.aspect = WGPUTextureAspect_All;

    WGPUTexelCopyBufferLayout layout{};
    layout.bytesPerRow = bytesPerRow;
    layout.rowsPerImage = rect.height;

    // The last row ends where its pixels do, not at bytesPerRow
    size_t numBytes = static_cast<size_t>(bytesPerRow) * (rect.height - 1) + rect.width * bytesPerPixel;
    WGPUExtent3D size{static_cast<uint32_t>(rect.width), static_cast<uint32_t>(rect.height), 1};
    wgpuQueueWriteTexture(context.getQueue(), &destination, pixels, numBytes, &layout, &size);
}

void WebGpuCanvasBackend::destroyTexture(TextureId texture)
{
    std::erase_if(mapsBindGroups, [texture](auto& group) { return group.first.has(texture); });
    auto hasTexture = [texture](auto& group) { return std::ranges::find(group.first, texture) != group.first.end(); };
    std::erase_if(bindGroups2d, hasTexture);
    std::erase_if(effectBindGroups, hasTexture);
    textures.erase(texture);
}

WGPUBindGroup WebGpuCanvasBackend::bindGroupOf(const CanvasTextures& ids)
{
    auto& group = bindGroups2d[ids];
    group.isInUse = true;
    if (!group.bindGroup) {
        WebGpuTextureView views[MaxCanvasTextures];
        WGPUBindGroupEntry entries[2 * MaxCanvasTextures]{};
        for (uint32_t i = 0; i < MaxCanvasTextures; i++) {
            auto found = textures.find(ids[i]);
            auto& texture = found == textures.end() ? textures.at(white) : found->second; // the shader doesn't read the white ones
            views[i].reset(wgpuTextureCreateView(texture.texture.get(), nullptr));
            entries[i].binding = i;
            entries[i].textureView = views[i].get();
            entries[MaxCanvasTextures + i].binding = MaxCanvasTextures + i;
            entries[MaxCanvasTextures + i].sampler = texture.isSharp ? sharpSampler.get() : smoothSampler.get();
        }
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = texturesLayout2d.get();
        descriptor.entryCount = 2 * MaxCanvasTextures;
        descriptor.entries = entries;
        group.bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
    return group.bindGroup.get();
}

WGPUBindGroup WebGpuCanvasBackend::bindGroupOf(const CanvasMaps& maps)
{
    auto& bindGroup = mapsBindGroups[maps];
    if (!bindGroup) {
        const auto ids = maps.all();
        std::array<WebGpuTextureView, ids.size()> views;
        std::array<WGPUBindGroupEntry, ids.size()> entries{};
        for (uint32_t i = 0; i < ids.size(); i++) {
            auto& texture = textures.at(ids[i] == NoTexture ? white : ids[i]); // the shader doesn't read the white ones
            views[i].reset(wgpuTextureCreateView(texture.texture.get(), nullptr));
            entries[i].binding = i;
            entries[i].textureView = views[i].get();
        }
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = mapsLayout.get();
        descriptor.entryCount = entries.size();
        descriptor.entries = entries.data();
        bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
    return bindGroup.get();
}

WebGpuBindGroup WebGpuCanvasBackend::createSkyBindGroup(WGPUTextureView sky, WGPUTextureView blurred)
{
    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].textureView = sky;
    entries[1].binding = 1;
    entries[1].textureView = blurred;
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = skyLayout.get();
    descriptor.entryCount = 2;
    descriptor.entries = entries;
    return WebGpuBindGroup{wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor)};
}

// ------------------------------------------------------------------ effects

void WebGpuCanvasBackend::prepareEffects()
{
    if (effectLayout) {
        return;
    }
    WGPUDevice device = context.getDevice();

    WGPUBindGroupLayoutEntry imageEntries[1 + MaxEffectImages]{};
    imageEntries[0].visibility = WGPUShaderStage_Fragment;
    imageEntries[0].sampler.type = WGPUSamplerBindingType_Filtering;
    for (uint32_t i = 1; i <= MaxEffectImages; i++) {
        imageEntries[i].binding = i;
        imageEntries[i].visibility = WGPUShaderStage_Fragment;
        imageEntries[i].texture.sampleType = WGPUTextureSampleType_Float;
        imageEntries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 1 + MaxEffectImages;
    layoutDesc.entries = imageEntries;
    effectImagesLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    // Each draw's numbers have to start at a multiple of 256 bytes
    static_assert(sizeof(CanvasEffectNumbers) % 256 == 0);
    WGPUBindGroupLayoutEntry numbersEntry{};
    numbersEntry.visibility = WGPUShaderStage_Fragment;
    numbersEntry.buffer.type = WGPUBufferBindingType_Uniform;
    numbersEntry.buffer.hasDynamicOffset = true;
    numbersEntry.buffer.minBindingSize = sizeof(CanvasEffectNumbers);
    layoutDesc.entryCount = 1;
    layoutDesc.entries = &numbersEntry;
    effectNumbersLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    const WGPUBindGroupLayout layouts[] = {effectImagesLayout.get(), effectNumbersLayout.get(), frameLayout.get()};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 3;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    effectLayout.reset(wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc));
}

WebGpuPipeline WebGpuCanvasBackend::createEffectPipeline(const EffectPipelines& effect, TargetKind kind)
{
    WGPUVertexAttribute attributes[2]{};
    attributes[0].format = WGPUVertexFormat_Float32x2;
    attributes[0].offset = offsetof(CanvasVertex, x);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(CanvasVertex, u);
    attributes[1].shaderLocation = 1;

    WGPUVertexBufferLayout vertices{};
    vertices.stepMode = WGPUVertexStepMode_Vertex;
    vertices.arrayStride = sizeof(CanvasVertex);
    vertices.attributeCount = 2;
    vertices.attributes = attributes;

    return createPipeline({&vertices, 1}, effect.shader.get(), effectLayout.get(), "mssm_vertexMain",
                          effect.blend == EffectBlend::light ? "mssm_lightMain" : "mssm_overMain",
                          WGPUPrimitiveTopology_TriangleList, kind, false, effect.blend);
}

CanvasEffect WebGpuCanvasBackend::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    prepareEffects();

    // First the program's code alone, so what's wrong after that is how it fits together with ours
    const std::string plainCode = withoutComments(code);
    WebGpuErrors ownErrors(context);
    createShader(code.c_str());
    if (auto error = ownErrors.finish()) {
        throw std::runtime_error(shaderMistake(name, *error));
    }
    if (!std::regex_search(plainCode, std::regex(R"(\bfn\s+effect\s*\()"))) {
        throw std::runtime_error("The shader " + name + " needs a function that starts with\n    fn effect(uv: vec2f) -> vec4f");
    }

    EffectPipelines effect;
    effect.blend = blend;
    WebGpuErrors functionErrors(context);
    effect.shader = createShader((code + EffectShaderCode).c_str());
    if (functionErrors.finish()) {
        throw std::runtime_error("In the shader " + name + ", effect has to take a vec2f and return a vec4f:\n    fn effect(uv: vec2f) -> vec4f");
    }

    WebGpuErrors pipelineErrors(context);
    effect.pipelines[0] = createEffectPipeline(effect, TargetKind::OnlyColor);
    if (auto error = pipelineErrors.finish()) {
        if (error->find("pipeline layout") == std::string::npos) {
            throw std::runtime_error("The graphics card's driver can't use the shader " + name + ". WebGPU says:\n" + *error);
        }
        throw std::runtime_error("The shader " + name + " uses something that an effect doesn't have. It can have\n"
                                 "    @group(0) @binding(0)  a sampler\n"
                                 "    @group(0) @binding(1)  to (" + std::to_string(MaxEffectImages) + "): the images, each a texture_2d<f32>\n"
                                 "    @group(1) @binding(0)  a var<uniform> with up to " + std::to_string(MaxEffectNumbers) + " numbers\n"
                                 "WebGPU says:\n" + *error);
    }

    effects.emplace(nextEffectId, std::move(effect));
    return {nextEffectId++, numImagesIn(plainCode)};
}

void WebGpuCanvasBackend::destroyEffect(EffectId effect)
{
    effects.erase(effect);
}

WGPUBindGroup WebGpuCanvasBackend::effectBindGroupOf(const CanvasTextures& ids)
{
    auto& group = effectBindGroups[ids];
    group.isInUse = true;
    if (!group.bindGroup) {
        WebGpuTextureView views[MaxEffectImages];
        WGPUBindGroupEntry entries[1 + MaxEffectImages]{};
        entries[0].sampler = smoothSampler.get();
        for (uint32_t i = 0; i < MaxEffectImages; i++) {
            auto& texture = textures.at(ids[i] == NoTexture ? white : ids[i]); // the shader doesn't have the white ones
            views[i].reset(wgpuTextureCreateView(texture.texture.get(), nullptr));
            entries[i + 1].binding = i + 1;
            entries[i + 1].textureView = views[i].get();
        }
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = effectImagesLayout.get();
        descriptor.entryCount = 1 + MaxEffectImages;
        descriptor.entries = entries;
        group.bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
    return group.bindGroup.get();
}

void WebGpuCanvasBackend::uploadEffectNumbers(const CanvasFrame& frame)
{
    if (!upload(effectNumbersBuffer, WGPUBufferUsage_Uniform, frame.effectNumbers.data(), frame.effectNumbers.size() * sizeof(CanvasEffectNumbers))) {
        return;
    }
    WGPUBindGroupEntry entry{};
    entry.buffer = effectNumbersBuffer.buffer.get();
    entry.size = sizeof(CanvasEffectNumbers);
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = effectNumbersLayout.get();
    descriptor.entryCount = 1;
    descriptor.entries = &entry;
    effectNumbersBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
}

void WebGpuCanvasBackend::drawEffect(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind)
{
    auto& effect = effects.at(draw.effect);
    auto& pipeline = effect.pipelines[static_cast<size_t>(kind)];
    if (!pipeline) {
        pipeline = createEffectPipeline(effect, kind);
    }
    auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
    auto numbersOffset = static_cast<uint32_t>(draw.effectNumbers * sizeof(CanvasEffectNumbers));
    wgpuRenderPassEncoderSetPipeline(pass, pipeline.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 0, effectBindGroupOf(draw.textures), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, effectNumbersBindGroup.get(), 1, &numbersOffset);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, frameBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer.buffer.get(), 0, frame.vertices.size() * sizeof(CanvasVertex));
    wgpuRenderPassEncoderDraw(pass, draw.vertexCount, 1, draw.firstVertex, 0);
}

WebGpuBuffer WebGpuCanvasBackend::createBuffer(WGPUBufferUsage usage, const void* data, uint64_t numBytes)
{
    WGPULimits limits{};
    wgpuDeviceGetLimits(context.getDevice(), &limits);
    if (numBytes > limits.maxBufferSize) {
        throw std::runtime_error("WebGPU: a mesh is too large for this GPU");
    }
    WGPUBufferDescriptor descriptor{};
    descriptor.usage = usage | WGPUBufferUsage_CopyDst;
    descriptor.size = numBytes;
    WebGpuBuffer buffer{wgpuDeviceCreateBuffer(context.getDevice(), &descriptor)};
    wgpuQueueWriteBuffer(context.getQueue(), buffer.get(), 0, data, numBytes);
    return buffer;
}

template <typename TVertex>
MeshId WebGpuCanvasBackend::addMesh(const std::vector<TVertex>& vertices, const std::vector<uint32_t>& indices)
{
    Mesh mesh;
    mesh.vertices = std::make_shared<WebGpuBuffer>(createBuffer(WGPUBufferUsage_Vertex, vertices.data(), vertices.size() * sizeof(TVertex)));
    mesh.indices = createBuffer(WGPUBufferUsage_Index, indices.data(), indices.size() * sizeof(uint32_t));
    mesh.indexCount = static_cast<uint32_t>(indices.size());
    mesh.hasBones = std::same_as<TVertex, SkinnedVertex>;
    meshes.emplace(nextMeshId, std::move(mesh));
    return nextMeshId++;
}

MeshId WebGpuCanvasBackend::createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    return addMesh(vertices, indices);
}

MeshId WebGpuCanvasBackend::createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    return addMesh(vertices, indices);
}

MeshId WebGpuCanvasBackend::createSimplerMesh(MeshId original, const std::vector<uint32_t>& indices)
{
    auto& from = meshes.at(original);
    Mesh mesh;
    mesh.vertices = from.vertices;
    mesh.indices = createBuffer(WGPUBufferUsage_Index, indices.data(), indices.size() * sizeof(uint32_t));
    mesh.indexCount = static_cast<uint32_t>(indices.size());
    mesh.hasBones = from.hasBones;
    meshes.emplace(nextMeshId, std::move(mesh));
    return nextMeshId++;
}

void WebGpuCanvasBackend::destroyMesh(MeshId mesh)
{
    meshes.erase(mesh);
}

// ------------------------------------------------------------- each frame

WebGpuTexture WebGpuCanvasBackend::createTarget(WGPUTextureFormat format)
{
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {targetWidth, targetHeight, 1};
    descriptor.format = format;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = numSamples;
    return WebGpuTexture{wgpuDeviceCreateTexture(context.getDevice(), &descriptor)};
}

void WebGpuCanvasBackend::createSamples()
{
    if (samples && samplesWidth == targetWidth && samplesHeight == targetHeight) {
        return;
    }
    samples = createTarget(targetFormat);
    samplesView.reset(wgpuTextureCreateView(samples.get(), nullptr));
    samplesWidth = targetWidth;
    samplesHeight = targetHeight;
}

void WebGpuCanvasBackend::createDepth()
{
    if (depth && depthWidth == targetWidth && depthHeight == targetHeight) {
        return;
    }
    depth = createTarget(DepthFormat);
    depthView.reset(wgpuTextureCreateView(depth.get(), nullptr));
    depthWidth = targetWidth;
    depthHeight = targetHeight;
}

WebGpuCanvasBackend::HaloPicture WebGpuCanvasBackend::createHaloPicture(uint32_t width, uint32_t height, WGPUTextureFormat format)
{
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {width, height, 1};
    descriptor.format = format;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    HaloPicture picture;
    picture.texture.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    picture.view.reset(wgpuTextureCreateView(picture.texture.get(), nullptr));
    picture.bindGroup = createTextureBindGroup(picture.view.get(), smoothSampler.get());
    return picture;
}

void WebGpuCanvasBackend::prepareHalos(const CanvasFrame& frame)
{
    WGPUDevice device = context.getDevice();
    if (!shrinkPipeline) {
        WGPUBindGroupLayoutEntry entries[2]{};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].buffer.type = WGPUBufferBindingType_Uniform;
        entries[1].buffer.minBindingSize = sizeof(float);
        WGPUBindGroupLayoutDescriptor layoutDesc{};
        layoutDesc.entryCount = 2;
        layoutDesc.entries = entries;
        haloShapesLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

        WGPUBufferDescriptor strengthDesc{};
        strengthDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        strengthDesc.size = 16;
        haloStrengthBuffer.reset(wgpuDeviceCreateBuffer(device, &strengthDesc));

        haloShader = createShader(HaloShaderCode);
        shrinkPipeline = createCopyPipeline(haloShader.get(), "shrinkMain", {.layouts = {textureLayout.get()}, .format = HaloFormat});
        addShrunkPipeline = createCopyPipeline(haloShader.get(), "shrinkMain", {.layouts = {textureLayout.get()}, .format = HaloFormat, .adds = true});
        growPipeline = createCopyPipeline(haloShader.get(), "growMain", {.layouts = {textureLayout.get()}, .format = HaloFormat, .adds = true});
    }
    if (!addHalosPipeline) {
        // Where the frame is already bright, a halo adds less, so the sum isn't more than white
        addHalosPipeline = createCopyPipeline(haloShader.get(), "addMain",
                                              {.layouts = {textureLayout.get(), haloShapesLayout.get()}, .format = targetFormat, .adds = true,
                                               .colorFactor = WGPUBlendFactor_OneMinusDst, .numSamples = numSamples});
    }
    if (halos.pictures.empty() || halos.width != targetWidth || halos.height != targetHeight) {
        halos = {};
        halos.width = targetWidth;
        halos.height = targetHeight;
        if (numSamples > 1) {
            halos.samples = createTarget(HaloShapesFormat);
            halos.samplesView.reset(wgpuTextureCreateView(halos.samples.get(), nullptr));
        }
        uint32_t numSizes = numHaloSizes(targetHeight);
        for (uint32_t size = 0; size <= numSizes; size++) {
            halos.pictures.push_back(createHaloPicture(std::max(targetWidth >> size, 1u), std::max(targetHeight >> size, 1u),
                                                       size == 0 ? HaloShapesFormat : HaloFormat));
        }
        WGPUBindGroupEntry entries[2]{};
        entries[0].binding = 0;
        entries[0].textureView = halos.pictures[0].view.get();
        entries[1].binding = 1;
        entries[1].buffer = haloStrengthBuffer.get();
        entries[1].size = sizeof(float);
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = haloShapesLayout.get();
        descriptor.entryCount = 2;
        descriptor.entries = entries;
        halos.shapesBindGroup.reset(wgpuDeviceCreateBindGroup(device, &descriptor));
    }
    if (frame.hasBrightHalos && !brightPipelines3d.triangles) {
        createPipelines3d(TargetKind::WithBright);
    }
    if (frame.hasBrightHalos && !halos.bright.texture) {
        if (numSamples > 1) {
            halos.brightSamples = createTarget(HaloFormat);
            halos.brightSamplesView.reset(wgpuTextureCreateView(halos.brightSamples.get(), nullptr));
        }
        halos.bright = createHaloPicture(targetWidth, targetHeight, HaloFormat);
    }
    const float strength = haloStrength(frame.glow, static_cast<uint32_t>(halos.pictures.size() - 1));
    wgpuQueueWriteBuffer(context.getQueue(), haloStrengthBuffer.get(), 0, &strength, sizeof(strength));
}

// Returns true if there is a new picture for the 3D shader
bool WebGpuCanvasBackend::prepareOcclusion(const CanvasOcclusion& occlusion)
{
    if (occlusion.distance <= 0) {
        return false;
    }
    WGPUDevice device = context.getDevice();
    if (!openPipeline) {
        WGPUBindGroupLayoutEntry entries[3]{};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Depth;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;
        entries[2].buffer.minBindingSize = sizeof(OcclusionSettings);
        WGPUBindGroupLayoutDescriptor layoutDesc{};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = entries;
        occlusionLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

        WGPUBufferDescriptor bufferDesc{};
        bufferDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        bufferDesc.size = sizeof(OcclusionSettings);
        occlusionSettings.reset(wgpuDeviceCreateBuffer(device, &bufferDesc));

        WebGpuShader shader = createShader(OcclusionShaderCode);
        const CopySettings copies{.layouts = {occlusionLayout.get()}, .format = OcclusionFormat};
        openPipeline = createCopyPipeline(shader.get(), "openMain", copies);
        smoothPipeline = createCopyPipeline(shader.get(), "smoothMain", copies);
    }
    OcclusionSettings settings{};
    mat4x4_dup(settings.toPlace, occlusion.toPlace);
    settings.distance = occlusion.distance;
    settings.strength = occlusion.strength;
    settings.scale = occlusion.scale;
    wgpuQueueWriteBuffer(context.getQueue(), occlusionSettings.get(), 0, &settings, sizeof(settings));

    auto& pictures = occlusionPictures;
    const uint32_t width = (targetWidth + 1) / 2;
    const uint32_t height = (targetHeight + 1) / 2;
    if (pictures.width == width && pictures.height == height) {
        return false;
    }
    pictures = {};
    pictures.width = width;
    pictures.height = height;
    auto create = [&](WebGpuTexture& texture, WebGpuTextureView& view, WGPUTextureFormat format) {
        WGPUTextureDescriptor descriptor{};
        descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        descriptor.dimension = WGPUTextureDimension_2D;
        descriptor.size = {width, height, 1};
        descriptor.format = format;
        descriptor.mipLevelCount = 1;
        descriptor.sampleCount = 1;
        texture.reset(wgpuDeviceCreateTexture(device, &descriptor));
        view.reset(wgpuTextureCreateView(texture.get(), nullptr));
    };
    create(pictures.depth, pictures.depthView, DepthFormat);
    create(pictures.rough, pictures.roughView, OcclusionFormat);
    create(pictures.openness, pictures.opennessView, OcclusionFormat);

    WebGpuTextureView whiteView{wgpuTextureCreateView(textures.at(white).texture.get(), nullptr)};
    auto createGroup = [&](WGPUTextureView from) {
        WGPUBindGroupEntry entries[3]{};
        entries[0].binding = 0;
        entries[0].textureView = pictures.depthView.get();
        entries[1].binding = 1;
        entries[1].textureView = from;
        entries[2].binding = 2;
        entries[2].buffer = occlusionSettings.get();
        entries[2].size = sizeof(OcclusionSettings);
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = occlusionLayout.get();
        descriptor.entryCount = 3;
        descriptor.entries = entries;
        return WebGpuBindGroup{wgpuDeviceCreateBindGroup(device, &descriptor)};
    };
    pictures.forRough = createGroup(whiteView.get()); // the shader doesn't read the white one
    pictures.forOpenness = createGroup(pictures.roughView.get());
    return true;
}

bool WebGpuCanvasBackend::upload(FrameBuffer& buffer, WGPUBufferUsage usage, const void* data, uint64_t numBytes)
{
    if (numBytes == 0) {
        return false;
    }
    bool mustGrow = numBytes > buffer.size;
    if (mustGrow) {
        // Leave room to grow, so this doesn't happen every frame
        WGPUBufferDescriptor descriptor{};
        descriptor.usage = usage | WGPUBufferUsage_CopyDst;
        descriptor.size = std::max<uint64_t>(numBytes * 2, 20000);
        buffer.buffer.reset(wgpuDeviceCreateBuffer(context.getDevice(), &descriptor));
        buffer.size = descriptor.size;
    }
    wgpuQueueWriteBuffer(context.getQueue(), buffer.buffer.get(), 0, data, numBytes);
    return mustGrow;
}

void WebGpuCanvasBackend::uploadEllipses(const CanvasFrame& frame)
{
    const CanvasEllipse unused{};
    auto ellipses = frame.ellipses.empty() ? std::span{&unused, 1} : std::span{frame.ellipses};
    if (!upload(ellipseBuffer, WGPUBufferUsage_Storage, ellipses.data(), ellipses.size_bytes())) {
        return;
    }
    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].buffer = canvasSize.get();
    entries[0].size = 2 * sizeof(float);
    entries[1].binding = 1;
    entries[1].buffer = ellipseBuffer.buffer.get();
    entries[1].size = WGPU_WHOLE_SIZE;
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = frameLayout.get();
    descriptor.entryCount = 2;
    descriptor.entries = entries;
    frameBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
}

void WebGpuCanvasBackend::upload3d(const CanvasFrame& frame)
{
    upload(vertexBuffer3d, WGPUBufferUsage_Vertex, frame.vertices3d.data(), frame.vertices3d.size() * sizeof(Vertex3dUV));
    upload(instanceBuffer, WGPUBufferUsage_Vertex, frame.instances.data(), frame.instances.size() * sizeof(CanvasInstance));

    auto& shadows = frame.shadows;
    bool hasShadows = shadows.distance > 0;
    auto mapWidth = static_cast<uint32_t>(shadows.mapWidth());
    auto mapHeight = static_cast<uint32_t>(shadows.mapHeight());
    bool hasNewShadowMap = hasShadows && (shadowMapWidth < mapWidth || shadowMapHeight < mapHeight);
    if (hasNewShadowMap) {
        createShadowMap(mapWidth, mapHeight);
    }

    bool hasNewOpenness = prepareOcclusion(frame.occlusion);

    // The light's views come after the draws
    std::vector<Settings3d> settings(frame.draws3d.size() + (hasShadows ? shadows.numViews : 0));
    for (size_t i = frame.draws3d.size(); i < settings.size(); i++) {
        mat4x4_dup(settings[i].viewProjection, shadows.lightViews[i - frame.draws3d.size()]);
    }
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        auto& s = settings[i];
        if (draw.hasShadows) {
            std::memcpy(s.lightViews, shadows.lightViews, shadows.numViews * sizeof(mat4x4));
            s.shadowViewSize = static_cast<float>(shadows.viewSize());
            s.shadowDistance = shadows.distance;
        }
        mat4x4_dup(s.viewProjection, draw.viewProjection);
        auto copy = [](float (&to)[3], const Vec3f& from) {
            to[0] = from.x;
            to[1] = from.y;
            to[2] = from.z;
        };
        copy(s.cameraPosition, draw.cameraPosition);
        copy(s.lightPosition, draw.lightPosition);
        copy(s.lightColor, draw.lightColor.toRealVec3<Vec3f>());
        s.numLights = static_cast<int32_t>(frame.lights.size());
        s.flags = draw.flags() + (draw.hasShadows && shadows.numViews == 6 ? 32 : 0) + (numSamples == 1 ? 128 : 0);
        s.skyLight = draw.skyLight;
        s.skyTurn = draw.skyTurn;
        s.exposure = draw.exposure;
        s.brightHalo = draw.brightHalo;
        s.haze = draw.haze;
        s.hazeFall = draw.hazeFall;
        copy(s.background, frame.background.toRealVec3<Vec3f>());
    }

    // The shader always has buffers for bones and lights, so without any it needs one that isn't used
    const BoneMatrix unused{};
    auto bones = frame.bones.empty() ? std::span{&unused, 1} : std::span{frame.bones};
    bool hasNewBones = upload(boneBuffer, WGPUBufferUsage_Storage, bones.data(), bones.size_bytes());
    const CanvasLight noLight{};
    auto lights = frame.lights.empty() ? std::span{&noLight, 1} : std::span{frame.lights};
    bool hasNewLights = upload(lightBuffer, WGPUBufferUsage_Storage, lights.data(), lights.size_bytes());
    bool hasNewSettings = upload(settingsBuffer, WGPUBufferUsage_Uniform, settings.data(), settings.size() * sizeof(Settings3d));
    if (hasNewBones || hasNewLights || hasNewSettings || hasNewShadowMap || hasNewOpenness) {
        WGPUBindGroupEntry entries[6]{};
        entries[0].binding = 0;
        entries[0].buffer = settingsBuffer.buffer.get();
        entries[0].size = SettingsSize;
        entries[1].binding = 1;
        entries[1].buffer = boneBuffer.buffer.get();
        entries[1].size = WGPU_WHOLE_SIZE;
        entries[2].binding = 2;
        entries[2].textureView = shadowMapView.get();
        entries[3].binding = 3;
        entries[3].sampler = shadowSampler.get();
        entries[4].binding = 4;
        entries[4].buffer = lightBuffer.buffer.get();
        entries[4].size = WGPU_WHOLE_SIZE;
        entries[5].binding = 5;
        entries[5].textureView = occlusionPictures.opennessView.get();
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = settingsLayout.get();
        descriptor.entryCount = 6;
        descriptor.entries = entries;
        settingsBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
        descriptor.layout = casterLayout.get();
        descriptor.entryCount = 2;
        casterBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
}

void WebGpuCanvasBackend::draw2d(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind)
{
    if (draw.effect != NoEffect) {
        drawEffect(pass, frame, draw, kind);
        return;
    }
    auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
    wgpuRenderPassEncoderSetPipeline(pass, kind == TargetKind::OnlyColor ? pipeline2d.get()
                                           : kind == TargetKind::WithBright ? brightPipelines3d.shapes2d.get() : pipelines3d.shapes2d.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 0, frameBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, bindGroupOf(draw.textures), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer.buffer.get(), 0, frame.vertices.size() * sizeof(CanvasVertex));
    wgpuRenderPassEncoderDraw(pass, draw.vertexCount, 1, draw.firstVertex, 0);
}

void WebGpuCanvasBackend::draw3d(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t index, bool isHalo)
{
    auto& draw = frame.draws3d[index];
    auto& texture = textures.at(draw.texture == NoTexture ? white : draw.texture);
    auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
    auto settingsOffset = static_cast<uint32_t>(index * sizeof(Settings3d));

    const Mesh* mesh = draw.mesh == NoMesh ? nullptr : &meshes.at(draw.mesh);
    bool hasBones = mesh && mesh->hasBones;
    auto& pipelines = frame.hasBrightHalos ? brightPipelines3d : pipelines3d;
    auto& cutOut = isHalo ? cutOuts.halos : frame.hasBrightHalos ? cutOuts.bright : cutOuts.triangles;
    auto& pipeline = draw.isCutOut ? (hasBones ? cutOut.skinned : cutOut.plain)
                     : isHalo ? (hasBones ? skinnedHaloPipeline : haloPipeline)
                     : draw.isLines ? pipelines.lines : hasBones ? pipelines.skinned : pipelines.triangles;

    wgpuRenderPassEncoderSetPipeline(pass, pipeline.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 0, settingsBindGroup.get(), 1, &settingsOffset);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, texture.repeatingBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, bindGroupOf(draw.maps), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 3, draw.sky == NoTexture ? noSky.get() : textures.at(draw.sky).skyBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);

    drawCopies(pass, frame, mesh, draw);
}

// Of a CanvasDraw3d or CanvasCaster, with the pipeline that is set
template <typename TDraw>
void WebGpuCanvasBackend::drawCopies(WGPURenderPassEncoder pass, const CanvasFrame& frame, const Mesh* mesh, const TDraw& draw)
{
    if (!mesh) {
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer3d.buffer.get(), 0, frame.vertices3d.size() * sizeof(Vertex3dUV));
        wgpuRenderPassEncoderDraw(pass, draw.vertexCount, draw.instanceCount, draw.firstVertex, draw.firstInstance);
    }
    else {
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, mesh->vertices->get(), 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderSetIndexBuffer(pass, mesh->indices.get(), WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDrawIndexed(pass, mesh->indexCount, draw.instanceCount, 0, 0, draw.firstInstance);
    }
}

// ordinary: without bones, then with
void WebGpuCanvasBackend::setDepthPipeline(WGPURenderPassEncoder pass, const std::array<WGPURenderPipeline, 2>& ordinary, const CutOutPipelines::Pair& cutOut,
                                           bool hasBones, TextureId cutOutTexture)
{
    if (cutOutTexture == NoTexture) {
        wgpuRenderPassEncoderSetPipeline(pass, ordinary[hasBones ? 1 : 0]);
        return;
    }
    wgpuRenderPassEncoderSetPipeline(pass, hasBones ? cutOut.skinned.get() : cutOut.plain.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 1, textures.at(cutOutTexture).repeatingBindGroup.get(), 0, nullptr);
}

void WebGpuCanvasBackend::drawShadowMap(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = shadowMapView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Store;
    depthAttachment.depthClearValue = 0.0f; // far
    WGPURenderPassDescriptor descriptor{};
    descriptor.depthStencilAttachment = &depthAttachment;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};

    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    auto lastView = static_cast<uint32_t>(-1);
    for (auto& caster : frame.shadows.casters) {
        if (caster.view != lastView) {
            lastView = caster.view;
            auto settingsOffset = static_cast<uint32_t>((frame.draws3d.size() + caster.view) * sizeof(Settings3d));
            auto rect = frame.shadows.viewRect(caster.view);
            wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, casterBindGroup.get(), 1, &settingsOffset);
            wgpuRenderPassEncoderSetViewport(pass.get(), static_cast<float>(rect.x), static_cast<float>(rect.y),
                                             static_cast<float>(rect.width), static_cast<float>(rect.height), 0, 1);
        }
        const Mesh* mesh = caster.mesh == NoMesh ? nullptr : &meshes.at(caster.mesh);
        setDepthPipeline(pass.get(), {casterPipeline.get(), skinnedCasterPipeline.get()}, cutOuts.casters, mesh && mesh->hasBones, caster.cutOutTexture);
        drawCopies(pass.get(), frame, mesh, caster);
    }
    wgpuRenderPassEncoderEnd(pass.get());
}

void WebGpuCanvasBackend::makeOcclusion(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    auto& pictures = occlusionPictures;
    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = pictures.depthView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Store;
    depthAttachment.depthClearValue = 1.0f; // far
    WGPURenderPassDescriptor descriptor{};
    descriptor.depthStencilAttachment = &depthAttachment;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        if (!draw.hasOcclusion) {
            continue;
        }
        auto settingsOffset = static_cast<uint32_t>(i * sizeof(Settings3d));
        auto clip = toPixels(draw.clip, frame, pictures.width, pictures.height);
        const Mesh* mesh = draw.mesh == NoMesh ? nullptr : &meshes.at(draw.mesh);
        setDepthPipeline(pass.get(), {occluderPipeline.get(), skinnedOccluderPipeline.get()}, cutOuts.occluders, mesh && mesh->hasBones, draw.isCutOut ? draw.texture : NoTexture);
        wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, casterBindGroup.get(), 1, &settingsOffset);
        wgpuRenderPassEncoderSetScissorRect(pass.get(), clip.x, clip.y, clip.width, clip.height);
        drawCopies(pass.get(), frame, mesh, draw);
    }
    wgpuRenderPassEncoderEnd(pass.get());
    pass.reset();

    fillTexture(encoder, pictures.roughView.get(), openPipeline.get(), pictures.forRough.get());
    fillTexture(encoder, pictures.opennessView.get(), smoothPipeline.get(), pictures.forOpenness.get());
}

// Only 3D uses them, so a program that keeps changing an image in 2D doesn't wait for this
void WebGpuCanvasBackend::makeSmallerCopies(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        auto make = [&](TextureId id) {
            if (id != NoTexture) {
                makeSmallerCopies(encoder, textures.at(id));
            }
        };
        make(draw.texture);
        make(draw.sky);
        std::ranges::for_each(draw.maps.all(), make);
    }
    for (auto& caster : frame.shadows.casters) { // some of them don't show
        if (caster.cutOutTexture != NoTexture) {
            makeSmallerCopies(encoder, textures.at(caster.cutOutTexture));
        }
    }
}

void WebGpuCanvasBackend::makeSmallerCopies(WGPUCommandEncoder encoder, Texture& texture)
{
    if (!texture.hasOldCopies) {
        return;
    }
    texture.hasOldCopies = false;

    auto viewSize = [&](uint32_t size) {
        WGPUTextureViewDescriptor descriptor{};
        descriptor.format = WGPUTextureFormat_RGBA8Unorm;
        descriptor.dimension = WGPUTextureViewDimension_2D;
        descriptor.baseMipLevel = size;
        descriptor.mipLevelCount = 1;
        descriptor.arrayLayerCount = 1;
        descriptor.aspect = WGPUTextureAspect_All;
        return WebGpuTextureView{wgpuTextureCreateView(texture.texture.get(), &descriptor)};
    };
    // Each copy is made from the one before
    WebGpuTextureView from = viewSize(0);
    for (uint32_t size = 1; size < texture.numSizes; size++) {
        WebGpuTextureView to = viewSize(size);
        WebGpuBindGroup bindGroup = createTextureBindGroup(from.get(), smoothSampler.get());
        fillTexture(encoder, to.get(), copyPipeline.get(), bindGroup.get());
        from = std::move(to);
    }
}

void WebGpuCanvasBackend::fillTexture(WGPUCommandEncoder encoder, WGPUTextureView to, WGPURenderPipeline pipeline, WGPUBindGroup from, bool adds)
{
    WGPURenderPassColorAttachment color{};
    color.view = to;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = adds ? WGPULoadOp_Load : WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    wgpuRenderPassEncoderSetPipeline(pass.get(), pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, from, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass.get(), 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass.get());
}

void WebGpuCanvasBackend::makeBlurredSkies(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        if (draw.sky != NoTexture) {
            makeBlurredSkies(encoder, textures.at(draw.sky));
        }
    }
}

// After the smaller copies, because these are made from them
void WebGpuCanvasBackend::makeBlurredSkies(WGPUCommandEncoder encoder, Texture& texture)
{
    if (!texture.hasOldBlur) {
        return;
    }
    texture.hasOldBlur = false;
    if (!texture.blurred) {
        WGPUTextureDescriptor descriptor{};
        descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        descriptor.dimension = WGPUTextureDimension_2D;
        descriptor.size = {BlurredSkyWidth, NumBlurredSkies * BlurredSkyHeight, 1};
        descriptor.format = BlurredSkyFormat;
        descriptor.mipLevelCount = 1;
        descriptor.sampleCount = 1;
        texture.blurred.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
        texture.blurredView.reset(wgpuTextureCreateView(texture.blurred.get(), nullptr));
        WebGpuTextureView sky{wgpuTextureCreateView(texture.texture.get(), nullptr)};
        texture.skyBindGroup = createSkyBindGroup(sky.get(), texture.blurredView.get());
    }
    fillTexture(encoder, texture.blurredView.get(), blurPipeline.get(), texture.repeatingBindGroup.get());
}

// All of the 3D shapes, and this many of the 2D draws
void WebGpuCanvasBackend::drawShapes(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t numDraws2d)
{
    if (!frame.draws3d.empty()) {
        // 2D shapes leave it in place
        wgpuRenderPassEncoderSetVertexBuffer(pass, 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    }
    const TargetKind kind = frame.draws3d.empty() ? TargetKind::OnlyColor
                              : frame.hasBrightHalos ? TargetKind::WithBright : TargetKind::WithDepth;
    size_t next3d = 0;
    for (size_t i = 0; i <= numDraws2d; i++) {
        while (next3d < frame.draws3d.size() && frame.draws3d[next3d].draws2dBefore <= i) {
            draw3d(pass, frame, next3d);
            next3d++;
        }
        if (i < numDraws2d) {
            draw2d(pass, frame, frame.draws[i], kind);
        }
    }
}

// After the 3D shapes are drawn, and before the 2D shapes on top of them
void WebGpuCanvasBackend::makeHalos(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    WGPURenderPassColorAttachment color{};
    color.view = halos.samples ? halos.samplesView.get() : halos.pictures[0].view.get();
    color.resolveTarget = halos.samples ? halos.pictures[0].view.get() : nullptr;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = halos.samples ? WGPUStoreOp_Discard : WGPUStoreOp_Store;

    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = depthView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Load;
    depthAttachment.depthStoreOp = WGPUStoreOp_Discard;

    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    descriptor.depthStencilAttachment = &depthAttachment;

    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        if (frame.draws3d[i].hasHalo) {
            draw3d(pass.get(), frame, i, true);
        }
    }
    wgpuRenderPassEncoderEnd(pass.get());

    auto& pictures = halos.pictures;
    for (size_t i = 1; i < pictures.size(); i++) {
        fillTexture(encoder, pictures[i].view.get(), shrinkPipeline.get(), pictures[i - 1].bindGroup.get());
        if (i == 1 && frame.hasBrightHalos) {
            fillTexture(encoder, pictures[1].view.get(), addShrunkPipeline.get(), halos.bright.bindGroup.get(), true);
        }
    }
    for (size_t i = pictures.size() - 1; i > 1; i--) {
        fillTexture(encoder, pictures[i - 1].view.get(), growPipeline.get(), pictures[i].bindGroup.get(), true);
    }
}

void WebGpuCanvasBackend::measureDrawing()
{
    if (!timer && context.canMeasureDrawing()) {
        timer.emplace(context);
    }
}

void WebGpuCanvasBackend::draw(const CanvasFrame& frame)
{
    if (!target) {
        return;
    }
    setSmoothEdges(frame.smoothEdges);
    if (frame.smoothEdges) {
        createSamples();
    }
    upload(vertexBuffer, WGPUBufferUsage_Vertex, frame.vertices.data(), frame.vertices.size() * sizeof(CanvasVertex));
    uploadEllipses(frame);
    uploadEffectNumbers(frame);

    const float size[] = {static_cast<float>(frame.width), static_cast<float>(frame.height)};
    wgpuQueueWriteBuffer(context.getQueue(), canvasSize.get(), 0, size, sizeof(size));

    bool has3d = !frame.draws3d.empty();
    if (has3d) {
        prepare3d();
        createDepth();
        upload3d(frame);
    }
    const bool hasHalos = frame.glow > 0; // only ever with 3D
    if (hasHalos) {
        prepareHalos(frame);
    }

    if (has3d) {
        prepareCutOuts(frame);
    }

    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};
    if (timer) {
        timer->start(encoder.get());
    }
    if (has3d) {
        makeSmallerCopies(encoder.get(), frame);
        makeBlurredSkies(encoder.get(), frame);
        if (frame.shadows.distance > 0) {
            drawShadowMap(encoder.get(), frame);
        }
        if (frame.occlusion.distance > 0) {
            makeOcclusion(encoder.get(), frame);
        }
    }

    WGPURenderPassColorAttachment colors[2]{};
    auto& color = colors[0];
    color.view = frame.smoothEdges ? samplesView.get() : target;
    color.resolveTarget = frame.smoothEdges && !hasHalos ? target : nullptr;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = frame.smoothEdges && !hasHalos ? WGPUStoreOp_Discard : WGPUStoreOp_Store; // of the samples, only the result in target is needed
    color.clearValue = {frame.background.rD(), frame.background.gD(), frame.background.bD(), 1.0};

    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = depthView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = hasHalos ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
    depthAttachment.depthClearValue = 1.0f;

    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = colors;
    descriptor.depthStencilAttachment = has3d ? &depthAttachment : nullptr;
    if (frame.hasBrightHalos) {
        auto& bright = colors[1];
        bright.view = frame.smoothEdges ? halos.brightSamplesView.get() : halos.bright.view.get();
        bright.resolveTarget = frame.smoothEdges ? halos.bright.view.get() : nullptr;
        bright.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        bright.loadOp = WGPULoadOp_Clear;
        bright.storeOp = frame.smoothEdges ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        descriptor.colorAttachmentCount = 2;
    }

    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder.get(), &descriptor)};
    drawShapes(pass.get(), frame, hasHalos ? frame.numDrawsUnder3d() : frame.draws.size());
    wgpuRenderPassEncoderEnd(pass.get());
    pass.reset();

    if (hasHalos) {
        makeHalos(encoder.get(), frame);

        // Go on where the first pass stopped
        color.loadOp = WGPULoadOp_Load;
        color.storeOp = frame.smoothEdges ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        color.resolveTarget = frame.smoothEdges ? target : nullptr;
        descriptor.colorAttachmentCount = 1;
        descriptor.depthStencilAttachment = nullptr;
        pass.reset(wgpuCommandEncoderBeginRenderPass(encoder.get(), &descriptor));
        wgpuRenderPassEncoderSetPipeline(pass.get(), addHalosPipeline.get());
        wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, halos.pictures[1].bindGroup.get(), 0, nullptr);
        wgpuRenderPassEncoderSetBindGroup(pass.get(), 1, halos.shapesBindGroup.get(), 0, nullptr);
        wgpuRenderPassEncoderDraw(pass.get(), 3, 1, 0, 0);
        for (size_t i = frame.numDrawsUnder3d(); i < frame.draws.size(); i++) {
            draw2d(pass.get(), frame, frame.draws[i], TargetKind::OnlyColor);
        }
        wgpuRenderPassEncoderEnd(pass.get());
        pass.reset();
    }

    if (timer) {
        timer->finish(encoder.get());
    }
    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
    WGPUCommandBuffer commandList = commands.get();
    if (context.isLost()) {
        return;
    }
    wgpuQueueSubmit(context.getQueue(), 1, &commandList);
    if (timer) {
        timer->wasSubmitted();
    }

    // Most programs draw the same textures in every frame. Others could need new groups all the time.
    auto wasUnused = [](auto& group) { return !std::exchange(group.second.isInUse, false); };
    std::erase_if(bindGroups2d, wasUnused);
    std::erase_if(effectBindGroups, wasUnused);
}

} // namespace mssm
