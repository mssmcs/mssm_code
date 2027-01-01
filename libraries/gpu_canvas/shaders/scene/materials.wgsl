// What surfaces do with light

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

// How much a surface with a material reflects of what is around the scene. This is Karis's
// approximation for GGX. The Vulkan shader does the same.
fn amountReflected(surface: Surface) -> vec3f {
    let toViewer = max(dot(surface.normal, surface.toCamera), 0.0);
    let r = surface.roughness * vec4f(-1.0, -0.0275, -0.572, 0.022) + vec4f(1.0, 0.0425, 1.04, -0.04);
    let edge = min(r.x * r.x, exp2(-9.28 * toViewer)) * r.x + r.y;
    return surface.shine * (r.z - 1.04 * edge) + r.w + 1.04 * edge;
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
