// How the wind moves plants. See Canvas3d::setWind.
//
// farthestSway in canvasrenderer3d.cpp has to know how far this can move something at most.
//
// The time and the moved air start over after as long as CanvasWind says. That only doesn't show if the
// numbers that multiply the time are multiples of 0.1, and those for the air multiples of 0.01.

// Where the wind moves a place of a mesh. Both places are in the world.
fn swayed(place: vec3f, instance: Instance) -> vec3f {
    let bendiness = instance.sway.z;
    if (bendiness <= 0.0) {
        return place;
    }
    let foot = (modelMatrix(instance) * vec4f(0.0, instance.sway.x, 0.0, 1.0)).xyz;
    let fullHeight = instance.sway.y * length(instance.model1.xyz);
    let height = clamp(place.y - foot.y, 0.0, fullHeight);
    let part = height / fullHeight; // from 0 at the foot to 1 at the top
    let speed = settings.wind.zw;
    let time = settings.windTime;

    // Gusts are waves of stronger wind, from 0 to 1, that travel over the land
    let air = foot.xz - settings.wind.xy;
    let gust = 0.5 + 0.28 * sin(0.11 * air.x + 0.05 * air.y) + 0.22 * sin(0.07 * air.y - 0.19 * air.x + 1.3);

    // The whole plant bends and swings back, each in its own time
    let own = 1.7 * foot.x + 2.3 * foot.z;
    let swing = 0.25 * sin(1.9 * time + own) * (0.4 + gust);
    var away = speed * (0.35 + gust + swing) * 0.006 * bendiness * height * part;
    away /= 1.0 + length(away) / max(height, 1e-6); // so it never lies flat
    var moved = place + vec3f(away.x, 0.0, away.y);
    moved.y -= dot(away, away) / max(2.0 * height, 1e-6); // it doesn't get longer

    if (instance.sway.w > 0.0) {
        return moved; // it has no branches, and is too far away for more
    }

    // Branches go up and down, the most at their ends. Leaves also shake.
    let strength = 0.0035 * length(speed) * gust * min(bendiness, 1.0);
    let out = length(place.xz - foot.xz);
    moved.y += strength * out * min(3.0 * part, 1.0) * sin(2.7 * time + own + 0.9 * place.x + 1.1 * place.z);
    if (instance.material.z > 0.0) {
        let shake = vec3f(sin(7.3 * time + 5.0 * place.x + 3.0 * place.y), sin(8.9 * time + 4.0 * place.z), sin(6.1 * time + 6.0 * place.y + 2.0 * place.x));
        moved += strength * min(height, 1.0) * shake;
    }
    return moved;
}
