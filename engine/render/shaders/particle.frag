#version 450

layout(set = 0, binding = 0) uniform ParticleUBO {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
    vec4 nearFarViewport; // x=near, y=far, z=invW, w=invH
} ubo;

layout(set = 0, binding = 4) uniform sampler2D uAtlas;
layout(set = 0, binding = 5) uniform sampler2D uSceneDepth;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColor;
layout(location = 0) out vec4 outColor;

float LinearizeDepth(float d, float nearZ, float farZ) {
    return (nearZ * farZ) / max(nearZ + d * (farZ - nearZ), 0.0001);
}

void main() {
    vec4 tex = texture(uAtlas, inUv);
    float alpha = tex.a * inColor.a;
    if (alpha < 0.01) {
        discard;
    }

    // Soft particle Reversed-Z depth occlusion & intersection fade
    vec2 screenUv = gl_FragCoord.xy * ubo.nearFarViewport.zw;
    float sceneD = texture(uSceneDepth, clamp(screenUv, 0.0, 1.0)).r;
    if (sceneD > 0.0001 && gl_FragCoord.z < sceneD) {
        discard;
    }
    float sceneLin = (sceneD > 0.0001)
                         ? LinearizeDepth(sceneD, ubo.nearFarViewport.x, ubo.nearFarViewport.y)
                         : ubo.nearFarViewport.y;
    float partLin = LinearizeDepth(gl_FragCoord.z, ubo.nearFarViewport.x, ubo.nearFarViewport.y);
    float softFade = clamp((sceneLin - partLin) * 2.5, 0.0, 1.0);

    outColor = vec4(tex.rgb * inColor.rgb, alpha * softFade);
}
