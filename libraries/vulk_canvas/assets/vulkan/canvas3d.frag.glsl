#version 450

// The color of triangles in 3D, with light

layout(set = 0, binding = 0) uniform sampler2D image;

// The same as Settings3d in vulkcanvasbackend.cpp
layout(set = 1, binding = 0) uniform Settings {
    mat4 viewProjection;
    mat4 model;
    vec3 cameraPosition;
    vec3 lightPosition;
    vec3 lightColor;
    float glows; // 1 if light does not change the color
    vec4 tint;
    uint firstBone; // of a mesh with bones
} settings;

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec2 fragUv;
layout(location = 3) in vec4 fragColor;

layout(location = 0) out vec4 outColor;

// Returns zero for a vector with no direction, instead of dividing by zero
vec3 direction(vec3 v) {
    return v / max(length(v), 1e-15);
}

void main() {
    vec4 color = fragColor * texture(image, fragUv);
    vec3 normal = direction(worldNormal);
    vec3 toLight = direction(settings.lightPosition - worldPosition);
    vec3 toCamera = direction(settings.cameraPosition - worldPosition);

    // The WebGPU shader does the same, so a program looks the same with both
    float ambient = 0.1;
    float facing = max(dot(normal, toLight), 0.0);
    float diffuse = 0.7 * facing;
    float shine = facing > 0.0 ? pow(max(dot(toCamera, reflect(-toLight, normal)), 0.0), 32.0) : 0.0;
    vec3 light = mix(settings.lightColor * (ambient + diffuse + shine), vec3(1.0), settings.glows);
    outColor = vec4(color.rgb * light, color.a);
}
