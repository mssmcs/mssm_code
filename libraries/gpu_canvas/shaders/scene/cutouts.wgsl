// Shapes with holes, such as leaves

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
