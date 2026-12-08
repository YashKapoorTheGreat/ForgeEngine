#version 450

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 view;
    mat4 cascadeLightSpace[3];
    mat4 spotLightSpace;
    vec4 cascadeSplits;
    vec4 cameraPos;
    vec4 dirLightDir;
    vec4 dirLightColor;
    vec4 spotLightPosRange;
    vec4 spotLightDirCos;
    vec4 spotLightColorInt;
    vec4 spotAngles;
    vec4 fogColorDensity;
    vec4 pointPosRadius[16];
    vec4 pointColorIntensity[16];
    uint pointLightCount;
    float time;
    float exposure;
    float bloomIntensity;
    vec4 debugParams;
    vec4 clipParams;
} frame;

layout(std430, set = 0, binding = 16) readonly buffer BoneSSBO {
    mat4 bones[128];
} boneBuf;

layout(push_constant) uniform DrawPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveAndAo;
    vec4 pbrParams; // x=metallic, y=roughness, z=uvScale, w=alphaCutoff
    uvec4 drawMeta; // x=entityId, y=flags (1=hasSkin, 2=tileArray, 4=cutout, 8=a2c)
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inTangent;
layout(location = 5) in ivec4 inJoints;
layout(location = 6) in vec4 inWeights;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUv;
layout(location = 3) out vec4 outColor;
layout(location = 4) out vec4 outTangent;
layout(location = 5) out float outViewZ;
layout(location = 6) out float outTileLayer;

void main() {
    vec4 localPos = vec4(inPos, 1.0);
    vec3 localNorm = inNormal;
    vec3 localTan = inTangent.xyz;
    bool hasSkin = (pc.drawMeta.y & 1u) != 0u;

    if (hasSkin) {
        ivec4 j = inJoints;
        mat4 skinMat = inWeights.x * boneBuf.bones[clamp(j.x, 0, 127)] +
                       inWeights.y * boneBuf.bones[clamp(j.y, 0, 127)] +
                       inWeights.z * boneBuf.bones[clamp(j.z, 0, 127)] +
                       inWeights.w * boneBuf.bones[clamp(j.w, 0, 127)];
        localPos = skinMat * localPos;
        localNorm = mat3(skinMat) * localNorm;
        localTan = mat3(skinMat) * localTan;
    }

    vec4 worldPos = pc.model * localPos;
    outWorldPos = worldPos.xyz;
    mat3 normalMat = transpose(inverse(mat3(pc.model)));
    outNormal = normalize(normalMat * localNorm);
    outTangent = vec4(normalize(mat3(pc.model) * localTan), inTangent.w);
    outUv = inUv * pc.pbrParams.z;
    outColor = inColor * pc.baseColor;
    outTileLayer = hasSkin ? 0.0 : float(max(inJoints.x, 0));
    vec4 viewPos = frame.view * worldPos;
    outViewZ = -viewPos.z;
    gl_Position = frame.viewProj * worldPos;
}
