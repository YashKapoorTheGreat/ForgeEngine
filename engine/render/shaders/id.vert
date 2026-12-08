#version 450

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 viewProj;
} frame;

layout(std430, set = 0, binding = 16) readonly buffer BoneSSBO {
    mat4 bones[128];
} boneBuf;

layout(push_constant) uniform DrawPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveAndAo;
    vec4 pbrParams;
    uvec4 drawMeta;
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 5) in ivec4 inJoints;
layout(location = 6) in vec4 inWeights;

void main() {
    vec4 localPos = vec4(inPos, 1.0);
    if ((pc.drawMeta.y & 1u) != 0u) {
        ivec4 j = inJoints;
        mat4 skinMat = inWeights.x * boneBuf.bones[clamp(j.x, 0, 127)] +
                       inWeights.y * boneBuf.bones[clamp(j.y, 0, 127)] +
                       inWeights.z * boneBuf.bones[clamp(j.z, 0, 127)] +
                       inWeights.w * boneBuf.bones[clamp(j.w, 0, 127)];
        localPos = skinMat * localPos;
    }
    gl_Position = frame.viewProj * pc.model * localPos;
}
