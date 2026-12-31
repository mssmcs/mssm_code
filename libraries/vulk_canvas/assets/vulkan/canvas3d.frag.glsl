#version 450

// The color of triangles in 3D, with light

layout(set = 0, binding = 0) uniform sampler2D image;

// The same as Settings3d in vulkcanvasbackend.cpp
layout(set = 1, binding = 0) uniform Settings {
    mat4 viewProjection;
    vec3 cameraPosition;
    float shadowDistance; // 0 if no shadows fall on the shapes
    vec3 lightPosition;
    vec3 lightColor;
    float shadowViewSize; // how many of the map's pixels each view is wide and high
    float skyLight; // how much light the sky gives, or 0 without one
    int numLights; // besides the one above
    int flags; // as in CanvasDraw3d::flags, plus 32 if the light has six views
    float skyTurn; // to the left, in radians
    float exposure; // as in CanvasDraw3d
    float brightHalo; // also
    mat4 lightViews[6]; // from the world to the shadow map
} settings;

layout(set = 1, binding = 2) uniform sampler2DShadow shadowMap;
layout(set = 1, binding = 4) uniform sampler2D openness; // see CanvasOcclusion

// The ones in CanvasMaps
layout(set = 2, binding = 0) uniform sampler2D bumps;
layout(set = 2, binding = 1) uniform sampler2D roughnessMap;
layout(set = 2, binding = 2) uniform sampler2D metalMap;

layout(set = 3, binding = 0) uniform sampler2D sky;
layout(set = 3, binding = 1) uniform sampler2D blurredSkies;

// The same as CanvasLight in canvasbackend.h
struct Light {
    vec3 position;
    float distance;
    vec3 color;
    float cosOuter;
    vec3 direction;
    float cosInner;
};

layout(std430, set = 1, binding = 3) readonly buffer Lights {
    Light lights[]; // has one that isn't used if there are none
};

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec2 fragUv;
layout(location = 3) in vec4 fragColor;
layout(location = 4) flat in vec2 glows; // 1 if light does not change the color, and how strong the halo is
layout(location = 5) flat in vec2 material; // roughness and metal, as in CanvasInstance

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outBright; // what the halos of bright spots are made from. Only frames with those have a picture for it.

// Returns zero for a vector with no direction, instead of dividing by zero
vec3 direction(vec3 v) {
    return v / max(length(v), 1e-15);
}

// Which of the light's six views has a point. See CanvasShadows in canvasbackend.h.
int lightViewOf(vec3 fromLight) {
    vec3 size = abs(fromLight);
    if (size.x >= size.y && size.x >= size.z) {
        return fromLight.x > 0.0 ? 0 : 1;
    }
    if (size.y >= size.z) {
        return fromLight.y > 0.0 ? 2 : 3;
    }
    return fromLight.z > 0.0 ? 4 : 5;
}

// How much of the light reaches a point in one of its views, from 0 to 1
float lightInView(int view, vec3 position, vec3 normal, vec3 toLight) {
    mat4 lightView = settings.lightViews[view];
    vec3 forward = vec3(lightView[0].w, lightView[1].w, lightView[2].w); // where the view looks

    // How far apart the map's pixels are at the point. The view's width is in what the first row has
    // across that direction.
    float widthPerUnit = length(cross(vec3(lightView[0].x, lightView[1].x, lightView[2].x), forward));
    float pixelSize = 2.0 / (widthPerUnit * settings.shadowViewSize) * (lightView * vec4(position, 1.0)).w;

    // The lookups are up to 3 of the map's pixels away, where the surface itself can be nearer to
    // the light. So this uses a point far enough above the surface that it can't be in its shadow.
    float slope = length(cross(normal, forward));
    vec3 above = position + pixelSize * (3.0 * slope * normal + 0.5 * toLight);

    vec4 inLight = lightView * vec4(above, 1.0);
    vec3 place = inLight.xyz / inLight.w;
    float toEdge = 1.0 - max(abs(place.x), abs(place.y));
    if (inLight.w <= 0.0 || toEdge <= 0.0 || place.z <= 0.0) {
        return 1.0; // the map doesn't have it
    }

    // The average of 9 lookups makes the edges soft
    vec2 inView = vec2(0.5 + 0.5 * place.x, 0.5 - 0.5 * place.y);
    vec2 pixel = 1.0 / vec2(textureSize(shadowMap, 0));
    vec2 uv = (vec2(view % 3, view / 3) + inView) * settings.shadowViewSize * pixel;
    float sum = 0.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            sum += textureLod(shadowMap, vec3(uv + vec2(x, y) * pixel, place.z), 0.0);
        }
    }
    return sum / 9.0;
}

// How far a point is from the edge of one of the light's views. It's 1 in the middle, and negative
// outside.
float toEdgeOfView(int view, vec3 position) {
    vec4 inLight = settings.lightViews[view] * vec4(position, 1.0);
    return inLight.w > 0.0 ? 1.0 - max(abs(inLight.x), abs(inLight.y)) / inLight.w : -1.0;
}

// How much of the light reaches a point, from 0 to 1. The WebGPU shader does the same.
float lightAt(vec3 position, vec3 normal, vec3 toLight) {
    if (settings.shadowDistance <= 0.0) {
        return 1.0;
    }
    // Shadows fade out where they end
    float farAway = length(position - settings.cameraPosition) / settings.shadowDistance;
    float strength = clamp((1.0 - farAway) * 10.0, 0.0, 1.0);
    if (strength <= 0.0) {
        return 1.0;
    }

    float light;
    if ((settings.flags & 32) != 0) {
        light = lightInView(lightViewOf(-toLight), position, normal, toLight); // another view follows at the edge
    } else {
        // The first view that has the point is the sharpest one. The lookups need some pixels around
        // the point, so it can't be right at the edge.
        int view = 0;
        float toEdge = toEdgeOfView(0, position);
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

// What a point of a surface does with light
struct Surface {
    vec3 position;
    vec3 normal;
    vec3 toCamera;
    vec3 color;      // of the light that it scatters
    vec3 shine;      // how much it reflects when it's seen from the front
    float roughness; // negative without a material
};

// How much of a light the surface sends to the camera, if nothing is between them. The WebGPU
// shader does the same.
vec3 reflected(Surface surface, vec3 toLight) {
    float facing = dot(surface.normal, toLight);
    if (facing <= 0.0) {
        return vec3(0.0);
    }
    if (surface.roughness < 0.0) {
        float shine = pow(max(dot(surface.toCamera, reflect(-toLight, surface.normal)), 0.0), 32.0);
        return surface.color * (0.7 * facing + shine);
    }

    // The usual formulas for materials: GGX, with Smith's shadowing and Schlick's Fresnel
    vec3 halfway = direction(toLight + surface.toCamera);
    float toViewer = max(dot(surface.normal, surface.toCamera), 0.001);
    float tilt = max(dot(surface.normal, halfway), 0.0);
    float a = surface.roughness * surface.roughness;
    float a2 = a * a;
    float spread = tilt * tilt * (a2 - 1.0) + 1.0;
    float highlight = a2 / (spread * spread); // times pi
    float visible = 0.5 / (facing * sqrt(toViewer * toViewer * (1.0 - a2) + a2) + toViewer * sqrt(facing * facing * (1.0 - a2) + a2));
    vec3 fresnel = surface.shine + (1.0 - surface.shine) * pow(1.0 - max(dot(surface.toCamera, halfway), 0.0), 5.0);
    return 0.7 * facing * (surface.color + highlight * visible * fresnel);
}

const float Pi = 3.14159265;

// Where the sky's picture has a direction. The WebGPU shader does the same for all of the sky.
vec2 placeInSky(vec3 toward) {
    float across = atan(toward.x, 1e-20 - toward.z); // never of 0 and 0
    return vec2(0.5 + (across + settings.skyTurn) / (2.0 * Pi), atan(length(toward.xz), toward.y + 1e-20) / Pi);
}

// change: how far the direction turns from one pixel of the screen to the next, in radians
vec3 sharpSky(vec3 toward, float change) {
    float height = float(textureSize(sky, 0).y);
    float copy = clamp(log2(max(change, 1e-9) * height / Pi), 0.0, float(textureQueryLevels(sky) - 1));
    vec2 place = placeInSky(toward);
    float edge = min(0.5 * exp2(ceil(copy)) / height, 0.5); // the picture only repeats to the sides
    place.y = clamp(place.y, edge, 1.0 - edge);
    return textureLod(sky, place, copy).rgb;
}

// One of the blurred copies, from 0 to 6. See NumBlurredSkies in canvasbackend.h.
vec3 blurredCopy(vec2 place, float number) {
    vec2 size = vec2(textureSize(blurredSkies, 0));
    float height = size.y / 7.0; // of each
    float down = clamp(place.y * height, 0.5, height - 0.5); // so it doesn't mix with the next one
    return textureLod(blurredSkies, vec2(place.x, (number * height + down) / size.y), 0.0).rgb;
}

vec3 blurredSky(vec3 toward, float roughness) {
    vec2 place = placeInSky(toward);
    float number = clamp(2.0 * log2(roughness / 0.125), 0.0, 6.0);
    float first = floor(number);
    return mix(blurredCopy(place, first), blurredCopy(place, min(first + 1.0, 6.0)), number - first);
}

vec3 reflectedSky(vec3 toward, float roughness, float change) {
    float sharpness = clamp(-2.0 * log2(roughness / 0.125), 0.0, 1.0);
    if (sharpness >= 1.0) {
        return sharpSky(toward, change);
    }
    vec3 blurred = blurredSky(toward, roughness);
    if (sharpness <= 0.0) {
        return blurred;
    }
    return mix(blurred, sharpSky(toward, change), sharpness);
}

// How much a surface with a material reflects of what is around the scene. This is Karis's
// approximation for GGX. The WebGPU shader does the same.
vec3 amountReflected(Surface surface) {
    float toViewer = max(dot(surface.normal, surface.toCamera), 0.0);
    vec4 r = surface.roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float edge = min(r.x * r.x, exp2(-9.28 * toViewer)) * r.x + r.y;
    return surface.shine * (r.z - 1.04 * edge) + r.w + 1.04 * edge;
}

// What there is to reflect without a sky: a bright horizon, a sky that is
// less bright and a dark ground. Metal would be almost black without it. The WebGPU shader does the same.
float surroundings(vec3 toward, float roughness) {
    float up = toward.y;
    float above = mix(0.95, 0.5, max(up, 0.0));
    float blur = mix(0.04, 1.0, roughness);
    return mix(0.15, above, smoothstep(-blur, blur, up));
}

// The light from CanvasFrame::lights. The WebGPU shader does the same.
vec3 otherLights(Surface surface) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < settings.numLights; i++) {
        Light light = lights[i];
        vec3 path = (light.position - surface.position) / light.distance;
        float fade = 1.0 - dot(path, path);
        if (fade <= 0.0) {
            continue; // too far away
        }
        vec3 toLight = direction(path);
        float cone = smoothstep(light.cosOuter, light.cosInner, dot(-toLight, light.direction));
        sum += light.color * (fade * fade * cone) * reflected(surface, toLight);
    }
    return sum;
}

// The normal of a surface with bumps. The WebGPU shader does the same.
//
// The bumps' picture says how far to lean to its right and to its top. How the position and uv change
// from one pixel to the next tells where those are, so meshes don't need to have them.
vec3 withBumps(vec3 normal, vec3 position, vec2 uv) {
    vec3 bump = texture(bumps, uv).xyz * 2.0 - 1.0;
    vec2 uvX = dFdx(uv);
    vec2 uvY = dFdy(uv);
    vec3 acrossX = cross(dFdy(position), normal);
    vec3 acrossY = cross(normal, dFdx(position));
    float side = sign(dot(dFdx(position), acrossX)); // -1 if the screen's y goes down
    vec3 right = side * (acrossX * uvX.x + acrossY * uvY.x);
    vec3 down = side * (acrossX * uvX.y + acrossY * uvY.y);
    float size = max(max(length(right), length(down)), 1e-15);
    return direction((bump.x * right - bump.y * down) / size + bump.z * normal);
}

// How much light gets to this pixel. The picture is half as large as the target.
float howOpen() {
    return textureLod(openness, 0.5 * gl_FragCoord.xy / vec2(textureSize(openness, 0)), 0.0).r;
}

// The color to show for this much light. See CanvasDraw3d::exposure. The WebGPU shader does the same.
//
// Most colors stay as they are. The brightest ones share what is left up to 1, and very bright ones
// slowly turn white. This is close to the formula called Khronos PBR Neutral.
vec3 exposed(vec3 light) {
    if (settings.exposure <= 0.0) {
        return light;
    }
    const float Start = 0.76; // colors up to here don't change
    const float Room = 1.0 - Start;
    vec3 color = light * settings.exposure;
    float brightness = max(color.r, max(color.g, color.b));
    if (brightness <= Start) {
        return color;
    }
    float shown = 1.0 - Room * Room / (brightness - Start + Room);
    float white = 1.0 - 1.0 / (0.15 * (brightness - shown) + 1.0);
    return mix(color * (shown / brightness), vec3(shown), white);
}

// How much brighter than white this is, for its halo. It starts a little above white, because a white
// surface in full light can be a little brighter than 1. What is only slightly above that has a weak one,
// so a bright part of the sky doesn't make everything pale. A sun can be thousands of times as bright,
// but its halo shouldn't fill the whole screen. The WebGPU shader does the same.
vec3 aboveWhite(vec3 light) {
    vec3 color = light * (settings.exposure > 0.0 ? settings.exposure : 1.0);
    float brightness = max(color.r, max(color.g, color.b));
    const float Start = 1.2;
    const float Most = 8.0;
    if (settings.brightHalo <= 0.0 || brightness <= Start) {
        return vec3(0.0);
    }
    float above = brightness - Start;
    float amount = above * above / (above + 1.0);
    return color * (settings.brightHalo * amount * Most / ((amount + Most) * brightness));
}

void main() {
    vec4 color = fragColor * texture(image, fragUv);
    vec3 flatNormal = direction(worldNormal);
    vec3 normal = flatNormal;
    float roughness = material.x;
    float metal = material.y;
    if ((settings.flags & 1) != 0) {
        normal = withBumps(flatNormal, worldPosition, fragUv);
    }
    if ((settings.flags & 2) != 0) {
        roughness *= texture(roughnessMap, fragUv).g;
    }
    if ((settings.flags & 4) != 0) {
        metal *= texture(metalMap, fragUv).b;
    }
    // The changes from pixel to pixel are only known before the code depends on the pixel
    vec3 toCamera = direction(settings.cameraPosition - worldPosition);
    bool isSky = (settings.flags & 16) != 0;
    vec3 toward = isSky ? -toCamera : reflect(-toCamera, normal);
    float change = max(length(dFdx(toward)), length(dFdy(toward)));
    if (isSky) {
        vec3 light = sharpSky(toward, change);
        outColor = vec4(exposed(light), 1.0);
        outBright = vec4(aboveWhite(light), 1.0);
        return;
    }
    if (glows.x != 0.0) {
        outColor = color;
        outBright = vec4(vec3(0.0), color.a);
        return;
    }

    Surface surface;
    surface.position = worldPosition;
    surface.normal = normal;
    surface.toCamera = toCamera;
    surface.color = color.rgb;
    surface.shine = vec3(0.0);
    surface.roughness = roughness;
    if (surface.roughness >= 0.0) {
        surface.roughness = max(surface.roughness, 0.08); // otherwise the reflection of a light is too small to see
        surface.color = color.rgb * (1.0 - metal);
        surface.shine = mix(vec3(0.04), color.rgb, metal);
    }

    // The WebGPU shader does the same, so a program looks the same with both
    vec3 toLight = direction(settings.lightPosition - surface.position);
    vec3 direct = reflected(surface, toLight);
    if (direct != vec3(0.0)) {
        direct *= lightAt(surface.position, flatNormal, toLight);
    }
    vec3 ambient = 0.1 * surface.color;
    vec3 skyLight = vec3(0.0); // the program's light doesn't change this
    if (settings.skyLight > 0.0) {
        // The blurriest copy is the average light that comes to a surface that faces each direction
        skyLight = settings.skyLight * surface.color * blurredCopy(placeInSky(normal), 6.0);
    }
    if (surface.roughness >= 0.0) {
        vec3 amount = amountReflected(surface);
        if ((settings.flags & 8) != 0) {
            skyLight += amount * reflectedSky(toward, surface.roughness, change);
        }
        else {
            ambient += amount * surroundings(toward, surface.roughness);
        }
    }
    vec3 lights = otherLights(surface);
    if ((settings.flags & 64) != 0) {
        float open = howOpen();
        ambient *= open;
        skyLight *= open;
        direct *= mix(1.0, open, 0.35);
        lights *= mix(1.0, open, 0.35);
    }
    vec3 light = settings.lightColor * (ambient + direct) + skyLight + lights;
    outColor = vec4(exposed(light), color.a);
    outBright = vec4(aboveWhite(light), color.a);
}
