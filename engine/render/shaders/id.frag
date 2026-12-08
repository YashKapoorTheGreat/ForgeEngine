#version 450

layout(push_constant) uniform DrawPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveAndAo;
    vec4 pbrParams;
    uint entityId;
} pc;

layout(location = 0) out vec4 outIdColor;

void main() {
    uint id = pc.entityId;
    float r = float(id & 0xFFu) / 255.0;
    float g = float((id >> 8u) & 0xFFu) / 255.0;
    float b = float((id >> 16u) & 0xFFu) / 255.0;
    outIdColor = vec4(r, g, b, 1.0);
}
