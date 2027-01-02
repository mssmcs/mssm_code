// How much of the light a point gets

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

// Shadows fade out where they end
fn shadowStrength(position: vec3f) -> f32 {
    let farAway = length(position - settings.cameraPosition) / settings.shadowDistance;
    return clamp((1.0 - farAway) * 10.0, 0.0, 1.0);
}

// How much of the light reaches a point, from 0 to 1.
fn lightAt(position: vec3f, normal: vec3f, toLight: vec3f) -> f32 {
    if (settings.shadowDistance <= 0.0) {
        return 1.0;
    }
    var strength = shadowStrength(position);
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

// The same for a point of a tree that is drawn as a flat picture. Its own shadow in the map is flat too, so that
// would make a hard line across the middle of the tree. Instead, this gets darker with the way that the light goes
// through the crown. fromMiddle is where the point is, compared to the card's radius.
fn lightAtCard(position: vec3f, fromMiddle: vec3f, radius: f32, normal: vec3f, toLight: vec3f) -> f32 {
    if (settings.shadowDistance <= 0.0) {
        return 1.0;
    }
    const Crown = 0.8; // how large it is, compared to the card
    let level = max(length(toLight.xz), 0.2);
    let toward = dot(fromMiddle.xz, toLight.xz) / level;
    let aside = dot(fromMiddle.xz, fromMiddle.xz) - toward * toward;
    let way = max(sqrt(max(Crown * Crown - aside, 0.0)) - toward, 0.0);
    let own = mix(1.0, exp(-1.0 * way), shadowStrength(position));

    // What else is in the way, from where the light comes into the tree. The tree itself can still be there in 3D.
    let edge = sqrt(max(1.0 - aside, 0.0));
    let outside = position + (max(edge - toward, 0.0) + 0.05) * radius / level * toLight;
    return own * lightAt(outside, normal, toLight);
}
