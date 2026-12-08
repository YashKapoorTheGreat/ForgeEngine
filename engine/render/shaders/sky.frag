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

layout(set = 0, binding = 4) uniform samplerCube uEnvMap;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

float SkyHash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float SkyNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = SkyHash(i);
    float b = SkyHash(i + vec2(1.0, 0.0));
    float c = SkyHash(i + vec2(0.0, 1.0));
    float d = SkyHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

void main() {
    vec4 ndc = vec4(inUv * 2.0 - 1.0, 0.5, 1.0);
    vec4 world = frame.invViewProj * ndc;
    vec3 dir = normalize(world.xyz / world.w - frame.cameraPos.xyz);

    vec3 sunDir = normalize(-frame.dirLightDir.xyz);
    vec3 moonDir = -sunDir;
    float sunElev = clamp(sunDir.y, -1.0, 1.0);
    float dayFactor = smoothstep(-0.14, 0.24, sunElev);
    float nightFactor = clamp(1.0 - smoothstep(-0.22, 0.08, sunElev), 0.0, 1.0);
    float duskFactor = exp(-pow((sunElev - 0.04) * 5.0, 2.0));

    float upT = clamp(dir.y, 0.0, 1.0);
    float horizonMask = pow(1.0 - upT, 3.2);

    vec3 envDay = textureLod(uEnvMap, dir, 0.0).rgb * vec3(0.78, 0.88, 1.05);
    vec3 dayZenith = mix(vec3(0.18, 0.44, 0.86), envDay, 0.45);
    vec3 nightZenith = vec3(0.012, 0.020, 0.055);
    vec3 twilightZenith = vec3(0.14, 0.12, 0.28);

    vec3 zenithCol = mix(nightZenith, dayZenith, dayFactor);
    zenithCol = mix(zenithCol, twilightZenith, duskFactor * 0.65);

    vec3 horizonBase = frame.fogColorDensity.rgb;
    vec3 env = mix(zenithCol, horizonBase, clamp(horizonMask * 1.15, 0.0, 1.0));

    // Warm horizon glow around sunrise / sunset azimuth
    float sunAzimuth = pow(max(dot(normalize(vec3(dir.x, 0.0, dir.z) + vec3(1e-4)),
                                   normalize(vec3(sunDir.x, 0.0, sunDir.z) + vec3(1e-4))), 0.0), 3.0);
    env += vec3(0.95, 0.38, 0.14) * duskFactor * sunAzimuth * pow(1.0 - upT, 2.0) * 0.95;

    // Stylized drifting voxel/layered clouds above horizon
    if (dir.y > 0.025) {
        vec2 cloudUv = dir.xz / (dir.y + 0.18) * 1.35 + vec2(frame.time * 0.012, frame.time * 0.005);
        float c1 = SkyNoise(floor(cloudUv * 4.0) * 0.25);
        float c2 = SkyNoise(floor(cloudUv * 8.0 + 7.3) * 0.125);
        float cloudDensity = smoothstep(0.54, 0.72, c1 * 0.68 + c2 * 0.32);
        float fadeHorizon = smoothstep(0.025, 0.20, dir.y);
        vec3 dayCloud = vec3(0.98, 0.99, 1.00);
        vec3 duskCloud = vec3(1.00, 0.62, 0.42);
        vec3 nightCloud = vec3(0.06, 0.08, 0.14);
        vec3 cloudCol = mix(nightCloud, dayCloud, dayFactor);
        cloudCol = mix(cloudCol, duskCloud, duskFactor * (0.45 + 0.55 * sunAzimuth));
        env = mix(env, cloudCol, cloudDensity * fadeHorizon * 0.72);
    }

    // Crisp twinkling starfield at twilight / night
    if (nightFactor > 0.02 && dir.y > 0.02) {
        vec2 starUv = vec2(atan(dir.z, dir.x), asin(clamp(dir.y, -1.0, 1.0))) * 160.0;
        vec2 cell = floor(starUv);
        vec2 local = fract(starUv) - 0.5;
        float h = SkyHash(cell);
        if (h > 0.982 && length(local) < 0.26) {
            float twinkle = 0.65 + 0.35 * sin(frame.time * 2.5 + h * 97.0);
            float starGlow = (1.0 - smoothstep(0.0, 0.26, length(local))) * twinkle;
            env += vec3(0.82, 0.90, 1.00) * starGlow * nightFactor * smoothstep(0.02, 0.25, dir.y) * 1.65;
        }
    }

    // Crisp sun disc (daytime / sunrise / sunset)
    float sunVis = smoothstep(-0.08, 0.04, sunElev);
    float sunDot = max(dot(dir, sunDir), 0.0);
    float sunDisc = smoothstep(0.9990, 0.9996, sunDot);
    float sunGlow = pow(sunDot, 36.0) * 0.42;
    env += frame.dirLightColor.rgb * (sunDisc * 16.0 + sunGlow) * sunVis;

    // Crisp moon disc (night)
    float moonVis = smoothstep(-0.05, 0.12, -sunElev);
    float moonDot = max(dot(dir, moonDir), 0.0);
    float moonDisc = smoothstep(0.9992, 0.9997, moonDot);
    float moonGlow = pow(moonDot, 64.0) * 0.22;
    env += vec3(0.74, 0.84, 1.00) * (moonDisc * 4.5 + moonGlow) * moonVis;

    outColor = vec4(env, 1.0);
}
