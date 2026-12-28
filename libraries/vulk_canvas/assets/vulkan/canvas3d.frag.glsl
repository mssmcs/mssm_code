#version 450

// The color of triangles in 3D, with light

layout(set = 0, binding = 0) uniform sampler2D image;

// The same as Settings3d in vulkcanvasbackend.cpp
layout(set = 1, binding = 0) uniform Settings {
    mat4 viewProjection;
    vec3 cameraPosition;
    float shadowDistance; // 0 if no shadows fall on the shapes
    vec3 lightPosition;
    float shadowPixelSize; // at a distance of 1 from the light
    vec3 lightColor;
    float shadowViewSize; // how many of the map's pixels each view is wide and high
    int numLightViews; // 1 or 6
    int numLights; // besides the one above
    mat4 lightViews[6]; // from the world to the shadow map
} settings;

layout(set = 1, binding = 2) uniform sampler2DShadow shadowMap;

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
layout(location = 4) flat in float glows; // 1 if light does not change the color

layout(location = 0) out vec4 outColor;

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

// How much of the light reaches a point, from 0 to 1. The WebGPU shader does the same.
float lightAt(vec3 position, vec3 normal, vec3 toLight) {
    if (settings.shadowDistance <= 0.0) {
        return 1.0;
    }
    // The lookups are up to 3 of the map's pixels away, where the surface itself can be nearer to
    // the light. So this uses a point far enough above the surface that it can't be in its shadow.
    int view = 0;
    mat4 lightView = settings.lightViews[0];
    if (settings.numLightViews > 1) {
        view = lightViewOf(-toLight);
        lightView = settings.lightViews[view];
    }
    float pixelSize = settings.shadowPixelSize * (lightView * vec4(position, 1.0)).w;
    vec3 forward = vec3(lightView[0].w, lightView[1].w, lightView[2].w); // where the view looks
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

    // Shadows fade out where they end. With six views, another view follows at the edge.
    float farAway = length(position - settings.cameraPosition) / settings.shadowDistance;
    float strength = clamp((1.0 - farAway) * 10.0, 0.0, 1.0);
    if (settings.numLightViews == 1) {
        strength *= clamp(toEdge * 20.0, 0.0, 1.0);
    }
    return mix(1.0, sum / 9.0, strength);
}

// How bright a light makes a surface, if nothing is between them. The WebGPU shader does the same.
float brightness(vec3 normal, vec3 toLight, vec3 toCamera) {
    float facing = dot(normal, toLight);
    if (facing <= 0.0) {
        return 0.0;
    }
    float shine = pow(max(dot(toCamera, reflect(-toLight, normal)), 0.0), 32.0);
    return 0.7 * facing + shine;
}

// The light from CanvasFrame::lights. The WebGPU shader does the same.
vec3 otherLights(vec3 position, vec3 normal, vec3 toCamera) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < settings.numLights; i++) {
        Light light = lights[i];
        vec3 path = (light.position - position) / light.distance;
        float fade = 1.0 - dot(path, path);
        if (fade <= 0.0) {
            continue; // too far away
        }
        vec3 toLight = direction(path);
        float cone = smoothstep(light.cosOuter, light.cosInner, dot(-toLight, light.direction));
        sum += light.color * (fade * fade * cone * brightness(normal, toLight, toCamera));
    }
    return sum;
}

void main() {
    vec4 color = fragColor * texture(image, fragUv);
    vec3 normal = direction(worldNormal);
    vec3 toLight = direction(settings.lightPosition - worldPosition);
    vec3 toCamera = direction(settings.cameraPosition - worldPosition);

    // The WebGPU shader does the same, so a program looks the same with both
    float ambient = 0.1;
    vec3 light = vec3(1.0);
    if (glows == 0.0) {
        float direct = brightness(normal, toLight, toCamera);
        if (direct > 0.0) {
            direct *= lightAt(worldPosition, normal, toLight);
        }
        light = settings.lightColor * (ambient + direct) + otherLights(worldPosition, normal, toCamera);
    }
    outColor = vec4(color.rgb * light, color.a);
}
