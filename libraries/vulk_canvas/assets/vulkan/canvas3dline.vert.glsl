#version 450

// For lines in 3D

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

layout(location = 0) in vec3 position;
layout(location = 3) in vec4 color;

layout(location = 0) out vec4 fragColor;

void main() {
    // The matrix has y going up, and Vulkan has it going down
    gl_Position = settings.viewProjection * settings.model * vec4(position, 1.0);
    gl_Position.y = -gl_Position.y;
    // A tiny bit closer, so lines show on top of the surfaces they are drawn on
    gl_Position.z -= 1e-6 * gl_Position.w;
    fragColor = color * settings.tint;
}
