#version 450

layout(push_constant) uniform OrthoPC {
    mat4 ortho;
    float srgbToLinear;
} pc;

layout(location = 0) in vec2 inPos;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec4 outColor;
layout(location = 2) out float outSrgbToLinear;

void main() {
    outUv = inUv;
    outColor = inColor;
    outSrgbToLinear = pc.srgbToLinear;
    gl_Position = pc.ortho * vec4(inPos, 0.0, 1.0);
}
