#version 450

layout(location = 0) out vec2 outUv;

void main() {
    vec2 pos = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    outUv = pos;
    // Reversed-Z far plane is 0.0
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
