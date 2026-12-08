#version 450

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 view;
} frame;

layout(set = 0, binding = 4) uniform sampler2D uDepthTex;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outAo;

vec3 ReconstructWorldTexel(ivec2 tc, ivec2 texSize, out float outDepth) {
    ivec2 c = clamp(tc, ivec2(0), texSize - ivec2(1));
    outDepth = texelFetch(uDepthTex, c, 0).r;
    vec2 uv = (vec2(c) + 0.5) / vec2(texSize);
    vec4 clip = vec4(uv * 2.0 - 1.0, outDepth, 1.0);
    vec4 world = frame.invViewProj * clip;
    return world.xyz / world.w;
}

float Hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void main() {
    ivec2 texSize = textureSize(uDepthTex, 0);
    ivec2 centerTc = clamp(ivec2(floor(inUv * vec2(texSize))), ivec2(0), texSize - ivec2(1));

    float d;
    vec3 pos = ReconstructWorldTexel(centerTc, texSize, d);
    if (d <= 0.0001) {
        outAo = vec4(1.0);
        return;
    }

    // Min-delta world-normal reconstruction using exact texel centers (eliminates sub-texel moire)
    float dL, dR, dD, dU;
    vec3 pL = ReconstructWorldTexel(centerTc - ivec2(1, 0), texSize, dL);
    vec3 pR = ReconstructWorldTexel(centerTc + ivec2(1, 0), texSize, dR);
    vec3 pD = ReconstructWorldTexel(centerTc - ivec2(0, 1), texSize, dD);
    vec3 pU = ReconstructWorldTexel(centerTc + ivec2(0, 1), texSize, dU);

    vec3 ddx = (abs(dR - d) <= abs(d - dL)) ? (pR - pos) : (pos - pL);
    vec3 ddy = (abs(dU - d) <= abs(d - dD)) ? (pU - pos) : (pos - pD);
    vec3 N = normalize(cross(ddy, ddx));

    const float radius = 0.75;
    float occ = 0.0;
    float angle = Hash(gl_FragCoord.xy) * 6.2831853;
    vec2 fTexSize = vec2(texSize);

    for (int i = 0; i < 16; ++i) {
        float fi = float(i) + 0.5;
        float theta = angle + fi * 2.3999632;
        float r = sqrt(fi / 16.0);
        vec2 sampleUv = clamp(inUv + vec2(cos(theta), sin(theta)) * r * 0.032, vec2(0.0), vec2(0.9999));
        ivec2 stc = ivec2(floor(sampleUv * fTexSize));
        float sd;
        vec3 spos = ReconstructWorldTexel(stc, texSize, sd);
        if (sd > 0.0001) {
            vec3 diff = spos - pos;
            float dist = length(diff);
            float rangeCheck = smoothstep(radius * 1.4, radius * 0.15, dist);
            float nDot = dot(N, diff / max(dist, 0.0001));
            float bias = 0.10 + 0.03 * dist;
            if (dist > 0.03 && nDot > bias && dist < radius) {
                occ += rangeCheck * smoothstep(bias, 0.70, nDot);
            }
        }
    }

    float ao = clamp(1.0 - (occ / 16.0) * 1.10, 0.30, 1.0);
    outAo = vec4(ao, ao, ao, 1.0);
}
