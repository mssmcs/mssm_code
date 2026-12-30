#version 450

// For VulkCanvasBackend: draws what the light sees into the shadow map. That only needs the depth.
// canvas3dskinnedcaster does the same for meshes with bones.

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

layout(location = 0) in vec3 position;
layout(location = 6) in mat4 instanceModel; // the same as in CanvasInstance in canvasbackend.h

void main() {
    // The matrix has y going up, and Vulkan has it going down
    gl_Position = settings.viewProjection * instanceModel * vec4(position, 1.0);
    gl_Position.y = -gl_Position.y;
}
