#version 450

// For a mesh that bends. The same as canvas3d, but each vertex first moves with its bones.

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

// The matrices of every mesh in the frame
layout(std430, set = 1, binding = 1) readonly buffer Bones {
    mat4 bones[];
};

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 color;
layout(location = 4) in uvec4 boneNumbers;
layout(location = 5) in vec4 weights;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 fragUv;
layout(location = 3) out vec4 fragColor;

// Returns zero for a vector with no direction, instead of dividing by zero
vec3 direction(vec3 v) {
    return v / max(length(v), 1e-15);
}

mat4 bone(uint number) {
    return bones[settings.firstBone + number];
}

void main() {
    mat4 bent = weights.x * bone(boneNumbers.x) + weights.y * bone(boneNumbers.y)
              + weights.z * bone(boneNumbers.z) + weights.w * bone(boneNumbers.w);
    mat4 model = settings.model * bent;
    vec4 world = model * vec4(position, 1.0);

    // This keeps normals at a right angle to the surface when the model is stretched. It is
    // the inverse transpose of the model matrix, times its determinant.
    vec3 x = model[0].xyz;
    vec3 y = model[1].xyz;
    vec3 z = model[2].xyz;
    mat3 normalMatrix = mat3(cross(y, z), cross(z, x), cross(x, y));
    bool mirrored = dot(x, cross(y, z)) < 0.0;

    // The matrix has y going up, and Vulkan has it going down
    gl_Position = settings.viewProjection * world;
    gl_Position.y = -gl_Position.y;
    worldPosition = world.xyz;
    worldNormal = direction(normalMatrix * normal) * (mirrored ? -1.0 : 1.0);
    fragUv = uv;
    fragColor = color * settings.tint;
}
