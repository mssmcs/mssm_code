// The color of each pixel of a scene, and of the halos

// How much light gets to this pixel. The picture is half as large as the target.
fn howOpen(pixel: vec2f) -> f32 {
    let size = vec2f(textureDimensions(openness));
    // The sampler would mix the edges with the other side of the picture
    let place = clamp(0.5 * pixel, vec2f(0.5), size - 0.5);
    return textureSampleLevel(openness, textureSampler, place / size, 0.0).r;
}

// The color of a surface before there is any light on it
fn paintAt(vertex: Vertex) -> vec4f {
    if ((settings.flags & 256) != 0) {
        return vertex.color * vec4f(blendedLayers(vertex), 1.0);
    }
    return vertex.color * textureSample(image, textureSampler, vertex.uv);
}

// Some of the light on the back of a leaf comes through
fn throughLeaf(surface: Surface, toLight: vec3f) -> vec3f {
    return 0.35 * max(-dot(surface.normal, toLight), 0.0) * surface.color;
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
    var inFront = 0.5;
    if ((settings.flags & 1) != 0) {
        normal = withBumps(flatNormal, vertex.worldPosition, vertex.uv);
        inFront = textureSample(bumps, textureSampler, vertex.uv).a; // only for a card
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
    var fromMiddle = vec3f(0.0); // only for a card
    if (vertex.cardRadius > 0.0) {
        surface.position += (2.0 * inFront - 1.0) * vertex.cardRadius * flatNormal;
        let toRight = direction(cross(vec3f(0.0, 1.0, 0.0), flatNormal));
        fromMiddle = (2.0 * fract(vertex.uv.x * 4.0) - 1.0) * toRight + (2.0 * inFront - 1.0) * flatNormal; // 4 as in cards.wgsl
    }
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

    let toLight = direction(settings.lightPosition - surface.position);
    var direct = reflected(surface, toLight);
    if (vertex.cardRadius > 0.0) {
        direct = max(direct, throughLeaf(surface, toLight)) * lightAtCard(surface.position, fromMiddle, vertex.cardRadius, flatNormal, toLight);
    }
    else if (any(direct > vec3f(0.0))) {
        direct *= lightAt(surface.position, flatNormal, toLight);
    }
    else if (vertex.material.z > 0.0) {
        direct = throughLeaf(surface, toLight) * lightAt(surface.position, -flatNormal, toLight);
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
// but its halo shouldn't fill the whole screen.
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

// These run for each sample of a pixel, which takes longer, but only a few trees fade at the same time
@fragment
fn fadingMain(vertex: Vertex, @builtin(sample_index) number: u32) -> @location(0) vec4f {
    let pixel = trianglePixel(seenSide(vertex));
    fadingSample(pixel, vertex, number);
    return vec4f(shown(pixel, vertex.worldPosition).rgb, 1.0);
}

@fragment
fn brightFadingMain(vertex: Vertex, @builtin(sample_index) number: u32) -> TwoColors {
    let pixel = trianglePixel(seenSide(vertex));
    fadingSample(pixel, vertex, number);
    let bright = brightPart(pixel, vertex.worldPosition);
    return TwoColors(vec4f(shown(pixel, vertex.worldPosition).rgb, 1.0), vec4f(bright, 1.0));
}

// Draws what the halos are made from. Dark colors have much weaker ones, because they don't look
// like a light. The alpha says how much of a pixel is something with a halo.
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

@fragment
fn lineMain(vertex: Vertex) -> @location(0) vec4f {
    return vec4f(hazed(vertex.color.rgb, vertex.worldPosition), vertex.color.a);
}
