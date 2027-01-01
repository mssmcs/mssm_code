// Fills a texture with a copy of a larger one, or with the blurred copies of a sky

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
