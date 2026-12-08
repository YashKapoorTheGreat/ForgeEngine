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

layout(push_constant) uniform DrawPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveAndAo;
    vec4 pbrParams;
    uvec4 drawMeta;
} pc;

layout(set = 0, binding = 4) uniform sampler2D uShadowAtlas;
layout(set = 0, binding = 5) uniform sampler2D uAlbedoMap;
layout(set = 0, binding = 6) uniform sampler2D uNormalMap;
layout(set = 0, binding = 7) uniform sampler2D uMetallicRoughnessMap;
layout(set = 0, binding = 8) uniform sampler2D uAoMap;
layout(set = 0, binding = 9) uniform sampler2D uEmissiveMap;
layout(set = 0, binding = 10) uniform samplerCube uIrradianceMap;
layout(set = 0, binding = 11) uniform samplerCube uPrefilteredEnvMap;
layout(set = 0, binding = 12) uniform sampler2D uBrdfLut;
layout(set = 0, binding = 13) uniform sampler2DArray uAlbedoArray;
layout(set = 0, binding = 14) uniform sampler2DArray uNormalArray;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inTangent;
layout(location = 5) in float inViewZ;
layout(location = 6) in float inTileLayer;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return GeometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           GeometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float SampleShadowQuadrant(mat4 lightSpace, vec2 quadOffset, vec3 worldPos, vec3 geomN, vec3 L, float normalOffset) {
    float cosTheta = dot(geomN, L);
    if (cosTheta <= 0.001) {
        return 0.0;
    }
    vec3 biasedPos = worldPos + geomN * (normalOffset * (1.0 - cosTheta) + normalOffset * 0.25);
    vec4 ls = lightSpace * vec4(biasedPos, 1.0);
    vec3 proj = ls.xyz / ls.w;
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (uv.x < 0.01 || uv.x > 0.99 || uv.y < 0.01 || uv.y > 0.99 || proj.z <= 0.0 || proj.z >= 1.0) {
        return 1.0;
    }
    vec2 atlasUv = quadOffset + uv * 0.5;
    float bias = max(0.00075 * (1.0 - cosTheta), 0.00025);
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(textureSize(uShadowAtlas, 0));
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 sampleUv = clamp(atlasUv + vec2(x, y) * texelSize, quadOffset + texelSize, quadOffset + 0.5 - texelSize);
            float d = texture(uShadowAtlas, sampleUv).r;
            shadow += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    return shadow / 9.0;
}

float SampleCSM(vec3 worldPos, vec3 geomN, vec3 L) {
    if (inViewZ < frame.cascadeSplits.x) {
        return SampleShadowQuadrant(frame.cascadeLightSpace[0], vec2(0.0, 0.0), worldPos, geomN, L, 0.025);
    } else if (inViewZ < frame.cascadeSplits.y) {
        return SampleShadowQuadrant(frame.cascadeLightSpace[1], vec2(0.5, 0.0), worldPos, geomN, L, 0.06);
    } else if (inViewZ < frame.cascadeSplits.z) {
        return SampleShadowQuadrant(frame.cascadeLightSpace[2], vec2(0.0, 0.5), worldPos, geomN, L, 0.14);
    }
    return 1.0;
}

vec3 EvalLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness, vec3 F0) {
    vec3 H = normalize(V + L);
    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / max(4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0), 0.0001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

void main() {
    bool useTileArray = (pc.drawMeta.y & 2u) != 0u;
    bool useCutout = (pc.drawMeta.y & 4u) != 0u;
    bool useA2C = (pc.drawMeta.y & 8u) != 0u;

    vec4 albedoSample = useTileArray
                            ? texture(uAlbedoArray, vec3(inUv, inTileLayer))
                            : texture(uAlbedoMap, inUv);
    vec3 albedo = albedoSample.rgb * inColor.rgb;
    float alpha = albedoSample.a * inColor.a;

    if (useCutout) {
        if (useA2C) {
            alpha = clamp((alpha - pc.pbrParams.w) / 0.12 + 0.5, 0.0, 1.0);
            if (alpha < 0.08) {
                discard;
            }
        } else if (alpha < pc.pbrParams.w) {
            discard;
        }
    }

    // Normal mapping via TBN
    vec3 N = normalize(inNormal);
    vec3 geomN = N;
    vec3 T = normalize(inTangent.xyz - N * dot(N, inTangent.xyz));
    vec3 B = cross(N, T) * inTangent.w;
    vec3 tangentNormal = (useTileArray
                              ? texture(uNormalArray, vec3(inUv, inTileLayer)).xyz
                              : texture(uNormalMap, inUv).xyz) * 2.0 - 1.0;
    N = normalize(mat3(T, B, N) * tangentNormal);

    int dbg = int(round(frame.debugParams.x));
    if (dbg == 1) {
        outColor = vec4(0.15, 0.95, 1.0, 1.0);
        return;
    } else if (dbg == 3) {
        vec2 fuv = fract(inUv);
        float oor = (inUv.x < 0.0 || inUv.x > 1.0 || inUv.y < 0.0 || inUv.y > 1.0) ? 0.45 : 0.0;
        outColor = vec4(fuv.x, fuv.y, oor, 1.0);
        return;
    } else if (dbg == 4) {
        outColor = vec4(N * 0.5 + 0.5, 1.0);
        return;
    } else if (dbg == 7) {
        if (useTileArray) {
            float layer = floor(inTileLayer + 0.5);
            float h1 = fract(sin(layer * 12.9898) * 43758.5453);
            float h2 = fract(sin((layer + 7.0) * 78.233) * 24634.6345);
            outColor = vec4(0.25 + 0.65 * h1, 0.25 + 0.65 * h2, 0.35 + 0.55 * fract(h1 + h2), 1.0);
            return;
        }
        vec2 grid = max(frame.debugParams.yz, vec2(1.0));
        vec2 scaled = inUv * grid;
        vec2 tile = floor(scaled);
        vec2 local = fract(scaled);
        vec2 texSize = vec2(textureSize(uAlbedoMap, 0));
        vec2 tilePx = texSize / grid;
        vec2 borderDist = min(local, 1.0 - local) * tilePx;
        float h1 = fract(sin(dot(tile, vec2(12.9898, 78.233))) * 43758.5453);
        float h2 = fract(sin(dot(tile, vec2(93.9898, 67.345))) * 24634.6345);
        vec3 tileCol = vec3(0.25 + 0.65 * h1, 0.25 + 0.65 * h2, 0.4 + 0.5 * fract(h1 + h2));
        if (borderDist.x < 1.5 || borderDist.y < 1.5) {
            tileCol = vec3(1.0, 0.08, 0.08);
        }
        outColor = vec4(tileCol, 1.0);
        return;
    } else if (dbg == 8) {
        float nearZ = max(frame.clipParams.x, 0.001);
        float farZ = max(frame.clipParams.y, nearZ + 1.0);
        float z = gl_FragCoord.z;
        float linZ = (nearZ * farZ) / max(nearZ + z * (farZ - nearZ), 0.0001);
        float vis = clamp(log(1.0 + linZ) / log(1.0 + farZ), 0.0, 1.0);
        outColor = vec4(vec3(1.0 - vis), 1.0);
        return;
    }

    vec4 mrSample = texture(uMetallicRoughnessMap, inUv);
    float metallic = clamp(mrSample.b * pc.pbrParams.x, 0.0, 1.0);
    float roughness = clamp(mrSample.g * pc.pbrParams.y, 0.04, 1.0);
    float ao = mix(1.0, texture(uAoMap, inUv).r, pc.emissiveAndAo.w);
    vec3 emissive = texture(uEmissiveMap, inUv).rgb * pc.emissiveAndAo.rgb;

    vec3 V = normalize(frame.cameraPos.xyz - inWorldPos);
    vec3 R = reflect(-V, N);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    // Directional Sun + 3-Cascade CSM
    {
        vec3 L = normalize(-frame.dirLightDir.xyz);
        vec3 radiance = frame.dirLightColor.rgb * frame.dirLightDir.w;
        float shadow = SampleCSM(inWorldPos, geomN, L);
        Lo += EvalLight(N, V, L, radiance, albedo, metallic, roughness, F0) * shadow;
    }

    // Spot Light with Shadow
    if (frame.spotLightColorInt.w > 0.01) {
        vec3 toLight = frame.spotLightPosRange.xyz - inWorldPos;
        float dist = length(toLight);
        float range = max(frame.spotLightPosRange.w, 0.01);
        if (dist < range) {
            vec3 L = toLight / max(dist, 0.0001);
            float theta = dot(L, normalize(-frame.spotLightDirCos.xyz));
            float innerCos = frame.spotAngles.x;
            float outerCos = frame.spotAngles.y;
            float spot = clamp((theta - outerCos) / max(innerCos - outerCos, 0.01), 0.0, 1.0);
            float atten = clamp(1.0 - dist / range, 0.0, 1.0);
            atten *= atten;
            float shadow = SampleShadowQuadrant(frame.spotLightSpace, vec2(0.5, 0.5), inWorldPos, geomN, L, 0.04);
            vec3 radiance = frame.spotLightColorInt.rgb * frame.spotLightColorInt.w * atten * spot;
            Lo += EvalLight(N, V, L, radiance, albedo, metallic, roughness, F0) * shadow;
        }
    }

    // Point Lights (Forward+ list)
    uint count = min(frame.pointLightCount, 16u);
    for (uint i = 0u; i < count; ++i) {
        vec3 toLight = frame.pointPosRadius[i].xyz - inWorldPos;
        float dist = length(toLight);
        float radius = max(frame.pointPosRadius[i].w, 0.01);
        if (dist < radius) {
            vec3 L = toLight / max(dist, 0.0001);
            float atten = clamp(1.0 - (dist / radius), 0.0, 1.0);
            atten *= atten;
            vec3 radiance = frame.pointColorIntensity[i].rgb * frame.pointColorIntensity[i].w * atten;
            Lo += EvalLight(N, V, L, radiance, albedo, metallic, roughness, F0);
        }
    }

    // Image-Based Lighting (Split-sum Diffuse Irradiance + Prefiltered Specular + BRDF LUT)
    vec3 F = FresnelSchlickRoughness(max(dot(N, V), 0.0), F0, roughness);
    vec3 kD = (1.0 - F) * (1.0 - metallic);
    vec3 irradiance = texture(uIrradianceMap, N).rgb;
    vec3 diffuseIbl = irradiance * albedo;

    const float kMaxReflectionLod = 4.0;
    vec3 prefiltered = textureLod(uPrefilteredEnvMap, R, roughness * kMaxReflectionLod).rgb;
    vec2 brdf = texture(uBrdfLut, vec2(max(dot(N, V), 0.0), roughness)).rg;
    vec3 specularIbl = prefiltered * (F * brdf.x + brdf.y);
    vec3 sunVecUp = -frame.dirLightDir.xyz;
    float skyLightScale = mix(0.14, 1.0, smoothstep(-0.22, 0.20, sunVecUp.y));
    float voxelCaveFactor =
        useTileArray ? clamp(dot(inColor.rgb, vec3(0.3333)) * 1.45, 0.08, 1.0) : 1.0;

    float hemi = N.y * 0.5 + 0.5;
    vec3 nightHemi = mix(vec3(0.025, 0.032, 0.060), vec3(0.055, 0.075, 0.14), hemi);
    vec3 dayHemi = mix(vec3(0.10, 0.11, 0.14), vec3(0.18, 0.23, 0.31), hemi);
    vec3 minHemi =
        mix(nightHemi, dayHemi, skyLightScale) * albedo * (1.0 - metallic) * voxelCaveFactor;
    vec3 iblAmbient =
        (kD * diffuseIbl * 0.72 + specularIbl * 0.85) * skyLightScale * voxelCaveFactor;
    vec3 ambient = max(iblAmbient, minHemi) * ao;

    vec3 color = ambient + Lo + emissive;

    if (dbg == 5) {
        vec3 L = normalize(-frame.dirLightDir.xyz);
        float csmShadow = SampleCSM(inWorldPos, geomN, L);
        vec3 cascadeTint = vec3(1.0);
        if (inViewZ < frame.cascadeSplits.x) cascadeTint = vec3(1.0, 0.55, 0.55);
        else if (inViewZ < frame.cascadeSplits.y) cascadeTint = vec3(0.55, 1.0, 0.55);
        else if (inViewZ < frame.cascadeSplits.z) cascadeTint = vec3(0.55, 0.70, 1.0);
        float ndl = max(dot(N, L), 0.0);
        outColor = vec4((vec3(csmShadow * ndl * 0.75 + length(Lo) * 0.15) * cascadeTint), 1.0);
        return;
    } else if (dbg == 6) {
        float vertAo = dot(inColor.rgb, vec3(0.3333));
        outColor = vec4(vec3(vertAo * ao), 1.0);
        return;
    } else if (dbg == 2 && frame.debugParams.w > 0.5) {
        float cs = frame.debugParams.w;
        vec2 chunkDist = min(mod(abs(inWorldPos.xz), cs), cs - mod(abs(inWorldPos.xz), cs));
        if (min(chunkDist.x, chunkDist.y) < 0.06) {
            color = vec3(2.0, 1.5, 0.0);
        }
    }

    // Exponential Distance Fog
    float dist = length(frame.cameraPos.xyz - inWorldPos);
    float fogFactor = 1.0 - exp(-dist * frame.fogColorDensity.w);
    color = mix(color, frame.fogColorDensity.rgb, clamp(fogFactor, 0.0, 0.85));

    outColor = vec4(color, alpha);
}
