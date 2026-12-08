#version 450

layout(push_constant) uniform BlurPC {
    vec2 direction;
} pc;

layout(set = 0, binding = 4) uniform sampler2D uTex;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uTex, 0));
    vec2 stepUv = pc.direction * texel * 1.5;
    const float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 res = texture(uTex, inUv).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        res += texture(uTex, clamp(inUv + stepUv * float(i), 0.0, 1.0)).rgb * w[i];
        res += texture(uTex, clamp(inUv - stepUv * float(i), 0.0, 1.0)).rgb * w[i];
    }
    outColor = vec4(res, 1.0);
}
