#version 450

layout(push_constant) uniform PostPC {
    uint selectedEntityId;
    float exposure;
    float bloomIntensity;
    float ssaoStrength;
    float applyGamma;
    float debugBypass;
    float brightness;
    float gamma;
    float fxaaEnabled;
} pc;

layout(set = 0, binding = 4) uniform sampler2D uHdrTex;
layout(set = 0, binding = 5) uniform sampler2D uSsaoTex;
layout(set = 0, binding = 6) uniform sampler2D uBloomTex;
layout(set = 0, binding = 7) uniform sampler2D uIdTex;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

vec3 ACESFilm(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float Luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

// Edge-directed FXAA without noisy CAS oversharpening
vec3 SampleCleanFXAA(vec2 uv) {
    vec3 cM = texture(uHdrTex, uv).rgb;
    if (pc.fxaaEnabled < 0.5) {
        return cM;
    }
    vec2 texel = 1.0 / vec2(textureSize(uHdrTex, 0));
    vec3 cN  = texture(uHdrTex, uv + vec2(0.0, -texel.y)).rgb;
    vec3 cS  = texture(uHdrTex, uv + vec2(0.0,  texel.y)).rgb;
    vec3 cE  = texture(uHdrTex, uv + vec2( texel.x, 0.0)).rgb;
    vec3 cW  = texture(uHdrTex, uv + vec2(-texel.x, 0.0)).rgb;
    vec3 cNW = texture(uHdrTex, uv + vec2(-texel.x, -texel.y)).rgb;
    vec3 cNE = texture(uHdrTex, uv + vec2( texel.x, -texel.y)).rgb;
    vec3 cSW = texture(uHdrTex, uv + vec2(-texel.x,  texel.y)).rgb;
    vec3 cSE = texture(uHdrTex, uv + vec2( texel.x,  texel.y)).rgb;

    float lM  = Luma(cM);
    float lN  = Luma(cN);
    float lS  = Luma(cS);
    float lE  = Luma(cE);
    float lW  = Luma(cW);
    float lNW = Luma(cNW);
    float lNE = Luma(cNE);
    float lSW = Luma(cSW);
    float lSE = Luma(cSE);

    float lMin = min(lM, min(min(lN, lS), min(lE, lW)));
    float lMax = max(lM, max(max(lN, lS), max(lE, lW)));
    float range = lMax - lMin;

    if (range < max(0.045, lMax * 0.12)) {
        return cM;
    }

    float edgeHorz = abs(lNW + lSW - 2.0 * lW) + 2.0 * abs(lN + lS - 2.0 * lM) + abs(lNE + lSE - 2.0 * lE);
    float edgeVert = abs(lNW + lNE - 2.0 * lN) + 2.0 * abs(lW + lE - 2.0 * lM) + abs(lSW + lSE - 2.0 * lS);
    bool isHorz = edgeHorz >= edgeVert;

    float lNeg = isHorz ? lN : lW;
    float lPos = isHorz ? lS : lE;
    vec2 stepDir = isHorz ? vec2(0.0, texel.y) : vec2(texel.x, 0.0);
    if (abs(lNeg - lM) >= abs(lPos - lM)) {
        stepDir = -stepDir;
    }

    float lAvg = 0.25 * (lN + lS + lE + lW);
    float subpix = clamp(abs(lAvg - lM) / max(range, 0.001), 0.0, 1.0);
    float blend = smoothstep(0.12, 0.85, subpix) * 0.5;
    vec3 edgeSample = texture(uHdrTex, uv + stepDir * blend).rgb;
    return mix(cM, edgeSample, 0.65 * blend);
}

uint DecodeId(vec4 rgba) {
    uint r = uint(round(rgba.r * 255.0));
    uint g = uint(round(rgba.g * 255.0));
    uint b = uint(round(rgba.b * 255.0));
    return r | (g << 8u) | (b << 16u);
}

void main() {
    if (pc.debugBypass > 0.5) {
        vec3 raw = texture(uHdrTex, inUv).rgb;
        if (pc.debugBypass > 1.5) {
            float ao = texture(uSsaoTex, inUv).r;
            raw *= mix(1.0, ao, pc.ssaoStrength);
        }
        outColor = vec4(clamp(raw, 0.0, 1.0), 1.0);
        return;
    }

    vec3 hdr = SampleCleanFXAA(inUv);
    float ao = texture(uSsaoTex, inUv).r;
    vec3 bloom = texture(uBloomTex, inUv).rgb;

    hdr *= mix(1.0, ao, pc.ssaoStrength);
    hdr += bloom * pc.bloomIntensity;
    hdr *= pc.exposure * max(pc.brightness, 0.05);

    vec3 mapped = ACESFilm(hdr);
    float g = max(pc.gamma, 0.5);
    vec3 ldr = (pc.applyGamma > 0.5) ? pow(mapped, vec3(1.0 / g)) : mapped;

    // Selection outline from Entity ID buffer
    if (pc.selectedEntityId != 0u) {
        uint centerId = DecodeId(texture(uIdTex, inUv));
        if (centerId != pc.selectedEntityId) {
            vec2 texel = 2.0 / vec2(textureSize(uIdTex, 0));
            bool edge = DecodeId(texture(uIdTex, inUv + vec2(texel.x, 0.0))) == pc.selectedEntityId ||
                        DecodeId(texture(uIdTex, inUv - vec2(texel.x, 0.0))) == pc.selectedEntityId ||
                        DecodeId(texture(uIdTex, inUv + vec2(0.0, texel.y))) == pc.selectedEntityId ||
                        DecodeId(texture(uIdTex, inUv - vec2(0.0, texel.y))) == pc.selectedEntityId;
            if (edge) {
                vec3 outline = vec3(1.0, 0.56, 0.10);
                ldr = (pc.applyGamma > 0.5) ? outline : pow(outline, vec3(2.2));
            }
        }
    }

    outColor = vec4(ldr, 1.0);
}
