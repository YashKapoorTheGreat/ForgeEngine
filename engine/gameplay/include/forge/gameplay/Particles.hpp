#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Math.hpp"
#include "forge/render/Renderer.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace forge::gameplay {

enum class ParticleShape : std::uint8_t {
    Point = 0,
    Cone,
    Sphere,
    Box
};

enum class ParticleBlend : std::uint8_t {
    Alpha = 0,
    Additive
};

enum class ParticlePreset : std::uint8_t {
    Fire = 0,
    Smoke,
    Sparks,
    Explosion,
    Rain,
    Magic
};

struct ColorStop {
    float t{0.0f};
    forge::math::Vec4 color{1.0f};
};

struct FloatKey {
    float t{0.0f};
    float value{1.0f};
};

struct ParticleInstance {
    forge::math::Vec3 pos{0.0f};
    forge::math::Vec3 vel{0.0f};
    float age{0.0f};
    float lifetime{1.0f};
    float size{0.3f};
    float rotation{0.0f};
    float angularVel{0.0f};
    std::uint8_t atlasCell{0};
    bool isSubParticle{false};
};

struct ParticleEmitterComponent {
    bool emitting{true};
    bool loop{true};
    ParticleBlend blendMode{ParticleBlend::Additive};
    ParticleShape shape{ParticleShape::Cone};
    forge::math::Vec3 shapeExtents{0.35f, 0.5f, 0.35f}; // cone angle/radius or box half-extents

    float ratePerSec{180.0f};
    std::uint32_t burstCount{0};
    std::uint32_t maxParticles{150000};
    float lifetimeMin{0.8f};
    float lifetimeMax{1.6f};
    float speedMin{2.0f};
    float speedMax{4.5f};
    float startSize{0.45f};
    float angularSpeed{1.5f};

    forge::math::Vec3 gravity{0.0f, 1.5f, 0.0f};
    float drag{0.3f};
    float turbulenceStrength{1.2f};
    float turbulenceFreq{1.8f};

    bool collideWithGround{false};
    float groundY{-0.5f};
    float bounce{0.4f};

    bool enableTrails{false};
    bool subEmitterOnDeath{false};
    bool sortByDepth{false};

    std::uint8_t atlasCell{1}; // 0=soft glow, 1=flame wisp, 2=spark, 3=smoke puff
    bool flipbookAnimate{false};

    std::vector<ColorStop> colorGradient{{0.0f, {1.0f, 0.9f, 0.4f, 1.0f}},
                                         {0.4f, {1.0f, 0.35f, 0.08f, 0.9f}},
                                         {1.0f, {0.2f, 0.05f, 0.02f, 0.0f}}};
    std::vector<FloatKey> sizeCurve{{0.0f, 0.5f}, {0.3f, 1.2f}, {1.0f, 0.1f}};

    float accumulator{0.0f};
    float elapsed{0.0f};
    std::uint32_t rngState{0x12345678u};
    std::vector<ParticleInstance> particles;
};

class ParticleSystem {
public:
    static void ApplyPreset(ParticleEmitterComponent& emitter, ParticlePreset preset);
    static void EmitBurst(ParticleEmitterComponent& emitter,
                          const forge::math::Vec3& origin,
                          std::uint32_t count);

    static void Update(float dt,
                       forge::ecs::Registry& registry,
                       forge::core::JobSystem* jobs = nullptr);

    static void BuildRenderBatch(const forge::ecs::Registry& registry,
                                 const forge::math::Vec3& cameraPos,
                                 forge::render::ParticleRenderBatch& outBatch);

    static void Render2D(const forge::ecs::Registry& registry, forge::render::SpriteBatch2D& batch);
};

} // namespace forge::gameplay
