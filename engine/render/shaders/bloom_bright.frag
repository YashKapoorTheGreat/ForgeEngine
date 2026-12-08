#version 450

layout(set = 0, binding = 4) uniform sampler2D uHdrTex;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 col = texture(uHdrTex, inUv).rgb;
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    float threshold = 1.05;
    float soft = clamp(lum - threshold, 0.0, 4.0) / max(lum, 0.001);
    outColor = vec4(col * soft, 1.0);
}
