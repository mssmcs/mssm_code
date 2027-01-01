// The sky, and what surfaces reflect of it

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

// What there is to reflect without a sky: a bright horizon, a sky that is
// less bright and a dark ground. Metal would be almost black without it. The Vulkan shader does the same.
fn surroundings(toward: vec3f, roughness: f32) -> f32 {
    let up = toward.y;
    let above = mix(0.95, 0.5, max(up, 0.0));
    let blur = mix(0.04, 1.0, roughness);
    return mix(0.15, above, smoothstep(-blur, blur, up));
}
