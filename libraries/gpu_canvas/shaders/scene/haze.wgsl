// The color that something has on the screen, with the exposure and the haze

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
