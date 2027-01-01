// Ground with several pictures that blend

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
