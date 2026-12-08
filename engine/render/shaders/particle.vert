#version 450

struct ParticleGpu {
    vec4 posSize;   // xyz world pos, w size
    vec4 color;     // rgba
    vec4 uvRectRot; // x=u0, y=v0, z=uvSize, w=rotationRad
};

layout(set = 0, binding = 0) uniform ParticleUBO {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
    vec4 nearFarViewport; // x=near, y=far
} ubo;

layout(std430, set = 0, binding = 16) readonly buffer ParticleSSBO {
    ParticleGpu particles[];
} buf;

layout(location = 0) out vec2 outUv;
layout(location = 1) out vec4 outColor;

const vec2 kQuadPos[6] = vec2[](
    vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5),
    vec2(-0.5, -0.5), vec2(0.5, 0.5),  vec2(-0.5, 0.5)
);

const vec2 kQuadUv[6] = vec2[](
    vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0)
);

void main() {
    ParticleGpu p = buf.particles[gl_InstanceIndex];
    vec2 local = kQuadPos[gl_VertexIndex];
    float c = cos(p.uvRectRot.w);
    float s = sin(p.uvRectRot.w);
    vec2 rotLocal = vec2(local.x * c - local.y * s, local.x * s + local.y * c) * p.posSize.w;

    vec3 worldPos = p.posSize.xyz + ubo.camRight.xyz * rotLocal.x + ubo.camUp.xyz * rotLocal.y;
    outUv = p.uvRectRot.xy + kQuadUv[gl_VertexIndex] * p.uvRectRot.z;
    outColor = p.color;
    gl_Position = ubo.viewProj * vec4(worldPos, 1.0);
}
