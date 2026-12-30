#version 450

// For a mesh that bends. The same as canvas3dcaster, but each vertex first moves with its bones.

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
layout(location = 4) in uvec4 boneNumbers;
layout(location = 5) in vec4 weights;

// The same as in CanvasInstance in canvasbackend.h
layout(location = 6) in mat4 instanceModel;
layout(location = 12) in uint firstBone;

mat4 bone(uint number) {
    return bones[firstBone + number];
}

void main() {
    mat4 bent = weights.x * bone(boneNumbers.x) + weights.y * bone(boneNumbers.y)
              + weights.z * bone(boneNumbers.z) + weights.w * bone(boneNumbers.w);

    // The matrix has y going up, and Vulkan has it going down
    gl_Position = settings.viewProjection * instanceModel * bent * vec4(position, 1.0);
    gl_Position.y = -gl_Position.y;
}
