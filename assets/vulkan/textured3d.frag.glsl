#version 450
#extension GL_ARB_separate_shader_objects : enable

layout(location = 0) in vec4 fragColor;  // Optional, depending on usage
layout(location = 1) in vec3 fragPos;
layout(location = 2) in vec3 fragNormal;
layout(location = 3) in vec2 fragTexCoord;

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
    vec4 tint;
} PushConstants;

// size must match VulkSurfaceRenderManager::MaxImages
layout(set = 0, binding = 1) uniform sampler2D texSampler[60];

layout(location = 0) out vec4 outColor;

// Returns zero for a vector with no direction, instead of dividing by zero
vec3 direction(vec3 v)
{
    return v / max(length(v), 1e-15);
}

vec4 light(vec4 color)
{
    vec3 norm = direction(fragNormal);
    if (PushConstants.glows != 0 || norm == vec3(0)) { // lines have no normal
        return color;
    }
    vec3 toLight = direction(ubo.lightPosition - fragPos);
    vec3 toCamera = direction(ubo.viewPos - fragPos);

    // The WebGPU shader does the same, so a program looks the same with both
    float ambient = 0.1;
    float facing = max(dot(norm, toLight), 0.0);
    float diffuse = 0.7 * facing;
    float shine = facing > 0.0 ? pow(max(dot(toCamera, reflect(-toLight, norm)), 0.0), 32.0) : 0.0;
    return vec4(color.rgb * ubo.lightColor * (ambient + diffuse + shine), color.a);
}

void main() {
    outColor = light(fragColor * texture(texSampler[PushConstants.textureId], fragTexCoord));
}
