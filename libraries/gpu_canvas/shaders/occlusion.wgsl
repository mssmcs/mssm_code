// Makes the darker corners. See CanvasOcclusion in canvasbackend.h.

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
