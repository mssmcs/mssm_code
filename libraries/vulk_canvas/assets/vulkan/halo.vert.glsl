#version 450

// One triangle that is larger than the texture

layout(location = 0) out vec2 uv;

void main() {
    uv = vec2(float(gl_VertexIndex & 1) * 2.0, float(gl_VertexIndex >> 1) * 2.0);
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
