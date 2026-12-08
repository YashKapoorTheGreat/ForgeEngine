#version 450

layout(set = 0, binding = 4) uniform sampler2D uTex;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec4 inColor;
layout(location = 2) in float inSrgbToLinear;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 col = texture(uTex, inUv) * inColor;
    if (inSrgbToLinear > 0.5) {
        col.rgb = pow(max(col.rgb, vec3(0.0)), vec3(2.2));
    }
    outColor = col;
}
