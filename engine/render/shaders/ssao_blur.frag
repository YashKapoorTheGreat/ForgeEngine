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
    vec4 clipParams; // x=near, y=far
} frame;

layout(set = 0, binding = 4) uniform sampler2D uSsaoRaw;
layout(set = 0, binding = 5) uniform sampler2D uDepthTex;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outAo;

float LinearizeDepthReversedZ(float d) {
    float nearZ = max(frame.clipParams.x, 0.001);
    float farZ = max(frame.clipParams.y, nearZ + 1.0);
    return (nearZ * farZ) / max(nearZ + d * (farZ - nearZ), 0.0001);
}

void main() {
    float centerD = texture(uDepthTex, inUv).r;
    if (centerD <= 0.0001) {
        outAo = vec4(1.0);
        return;
    }

    float centerLin = LinearizeDepthReversedZ(centerD);
    vec2 texel = 1.0 / vec2(textureSize(uSsaoRaw, 0));
    float depthThresh = max(0.25, centerLin * 0.055);

    float sum = 0.0;
    float weightSum = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec2 uv = clamp(inUv + vec2(float(x), float(y)) * texel, vec2(0.0), vec2(1.0));
            float sD = texture(uDepthTex, uv).r;
            if (sD <= 0.0001) {
                continue;
            }
            float sLin = LinearizeDepthReversedZ(sD);
            float dist2 = float(x * x + y * y);
            float wSpatial = exp(-dist2 * 0.22);
            float wDepth = exp(-abs(sLin - centerLin) / depthThresh);
            float w = wSpatial * wDepth;
            sum += texture(uSsaoRaw, uv).r * w;
            weightSum += w;
        }
    }

    float blurred = (weightSum > 0.0001) ? (sum / weightSum) : texture(uSsaoRaw, inUv).r;
    outAo = vec4(blurred, blurred, blurred, 1.0);
}
