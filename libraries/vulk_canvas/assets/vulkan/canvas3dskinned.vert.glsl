#version 450

// For a mesh that bends. The same as canvas3d, but each vertex first moves with its bones.

// The same as Settings3d in vulkcanvasbackend.cpp
layout(set = 1, binding = 0) uniform Settings {
    mat4 viewProjection;
    vec3 cameraPosition;
    float shadowDistance; // 0 if no shadows fall on the shapes
    vec3 lightPosition;
    float shadowPixelSize; // at a distance of 1 from the light
    vec3 lightColor;
    float shadowViewSize; // how many of the map's pixels each view is wide and high
    float skyLight; // how much light the sky gives, or 0 without one
    int numLights; // besides the one above
    int flags; // as in CanvasDraw3d::flags
    float skyTurn; // to the left, in radians
    float exposure; // as in CanvasDraw3d
    float brightHalo; // also
    mat4 lightViews[6]; // from the world to the shadow map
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

// The same as CanvasInstance in canvasbackend.h
layout(location = 6) in mat4 instanceModel;
layout(location = 10) in vec4 tint;
layout(location = 11) in vec2 instanceGlows; // glows and halo
layout(location = 13) in vec2 instanceMaterial; // roughness and metal
layout(location = 12) in uint firstBone;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 fragUv;
layout(location = 3) out vec4 fragColor;
layout(location = 4) flat out vec2 glows;
layout(location = 5) flat out vec2 material;

invariant gl_Position; // halos are drawn at the same depth again

// Returns zero for a vector with no direction, instead of dividing by zero
vec3 direction(vec3 v) {
    return v / max(length(v), 1e-15);
}

mat4 bone(uint number) {
    return bones[firstBone + number];
}

void main() {
    mat4 bent = weights.x * bone(boneNumbers.x) + weights.y * bone(boneNumbers.y)
              + weights.z * bone(boneNumbers.z) + weights.w * bone(boneNumbers.w);
    mat4 model = instanceModel * bent;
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
    fragColor = color * tint;
    glows = instanceGlows;
    material = instanceMaterial;
}
