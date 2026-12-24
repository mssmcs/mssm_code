#version 450
#extension GL_ARB_separate_shader_objects : enable

// The same as textured3d.vert.glsl, but the mesh bends with its bones


// https://paroj.github.io/gltut/Illumination/Tut09%20Normal%20Transformation.html

layout(binding = 0) uniform UniformBufferObject {
    mat4 view;       // 2D view matrix or default view matrix
    mat4 proj;       // 2D projection matrix or default projection matrix
    mat4 view3d;     // 3D-specific view matrix
    mat4 proj3d;     // 3D-specific projection matrix
    vec3 lightPosition;
    vec3 lightColor;
    vec3 viewPos;    // Camera position
} ubo;

layout( push_constant ) uniform constants
{
    mat4 model;
    int textureId;
    int glows; // not 0 if light doesn't change the color
    int firstBone; // of this mesh
    vec4 tint;
} PushConstants;

// The bones of every mesh in the frame
layout(set = 2, binding = 3) readonly buffer Bones {
    mat4 bones[];
};

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inColor;
layout(location = 4) in uvec4 inBones;
layout(location = 5) in vec4 inWeights;

layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec3 fragPos;
layout(location = 2) out vec3 fragNormal;
layout(location = 3) out vec2 fragTexCoord;

// Returns zero for a vector with no direction, instead of dividing by zero
vec3 direction(vec3 v)
{
    return v / max(length(v), 1e-15);
}

// The matrix for this vertex, from the bones that it belongs to
mat4 bent()
{
    mat4 result = mat4(0.0);
    for (int i = 0; i < 4; i++) {
        result += inWeights[i] * bones[PushConstants.firstBone + inBones[i]];
    }
    return result;
}

void main() {
    mat4 model = PushConstants.model * bent();
    gl_Position = ubo.proj3d * ubo.view3d * model * vec4(inPosition, 1.0);
    fragPos = vec3(model * vec4(inPosition, 1.0));
    fragColor = inColor * PushConstants.tint;
    fragTexCoord = inUV;

    fragNormal = direction(mat3(transpose(inverse(model))) * inNormal);
}
