#version 450

layout(std430, set = 0, binding = 16) readonly buffer BoneSSBO {
    mat4 bones[128];
} boneBuf;

layout(push_constant) uniform ShadowPC {
    mat4 lightSpaceModel;
    uint hasSkin;
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inTangent;
layout(location = 5) in ivec4 inJoints;
layout(location = 6) in vec4 inWeights;

void main() {
    vec4 localPos = vec4(inPos, 1.0);
    if (pc.hasSkin != 0u) {
        ivec4 j = inJoints;
        mat4 skinMat = inWeights.x * boneBuf.bones[clamp(j.x, 0, 127)] +
                       inWeights.y * boneBuf.bones[clamp(j.y, 0, 127)] +
                       inWeights.z * boneBuf.bones[clamp(j.z, 0, 127)] +
                       inWeights.w * boneBuf.bones[clamp(j.w, 0, 127)];
        localPos = skinMat * localPos;
    }
    gl_Position = pc.lightSpaceModel * localPos;
}
