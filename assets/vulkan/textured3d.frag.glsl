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
} PushConstants;

// size must match VulkCanvas::maxNumTextures
layout(set = 0, binding = 1) uniform sampler2D texSampler[20];

layout(location = 0) out vec4 outColor;

void main() {
    // Normalize normal vector
    vec3 norm = fragNormal;

    vec4 baseColor = fragColor * texture(texSampler[PushConstants.textureId], fragTexCoord);
    baseColor.rgb = pow(baseColor.rgb, vec3(2.2)); // light adds up only in linear color

    vec4 litColor = vec4(ubo.lightColor, 1.0) * baseColor;

    // Ambient lighting
    vec4 ambient = 0.1 * litColor; // Flexible ambient color

    ambient = ambient * vec4(ambient.a, ambient.a, ambient.a, 0);
    ambient.a = baseColor.a;

    // Diffuse lighting
    vec3 lightDir = normalize(ubo.lightPosition - fragPos);
    float diff = max(dot(norm, lightDir), 0.0);
    vec4 diffuse = 0.7* diff * litColor;

    diffuse = diffuse * vec4(diffuse.a, diffuse.a, diffuse.a, 0);
    diffuse.a = baseColor.a;

    // Specular lighting
    vec3 viewDir = normalize(ubo.viewPos - fragPos);
    vec3 reflectDir = reflect(-lightDir, norm);
    float shininess = 32.0; // Adjust shininess or pass it as a uniform
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), shininess);
    vec4 specular = spec * litColor;

    // Combine results
    vec4 result = ambient + diffuse + specular;

    result.a = baseColor.a; // hack

    outColor = vec4(pow(result.rgb, vec3(1.0 / 2.2)), result.a); // back to the screen's color
}
