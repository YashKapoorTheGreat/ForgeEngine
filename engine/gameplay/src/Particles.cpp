#include "forge/gameplay/Particles.hpp"

#include "forge/assets/SceneSerializer.hpp"

#include <algorithm>
#include <cmath>

namespace forge::gameplay {

namespace {

float NextRand01(std::uint32_t& state) {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return static_cast<float>(state & 0xFFFFFFU) / static_cast<float>(0x1000000U);
}

float EvalFloatCurve(const std::vector<FloatKey>& keys, float t) {
    if (keys.empty()) {
        return 1.0f;
    }
    if (t <= keys.front().t) {
        return keys.front().value;
    }
    if (t >= keys.back().t) {
        return keys.back().value;
    }
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        if (t >= keys[i].t && t <= keys[i + 1].t) {
            const float span = std::max(keys[i + 1].t - keys[i].t, 1e-5f);
            const float alpha = (t - keys[i].t) / span;
            return keys[i].value + (keys[i + 1].value - keys[i].value) * alpha;
        }
    }
    return keys.back().value;
}

forge::math::Vec4 EvalColorGradient(const std::vector<ColorStop>& stops, float t) {
    if (stops.empty()) {
        return {1.0f, 1.0f, 1.0f, 1.0f};
    }
    if (t <= stops.front().t) {
        return stops.front().color;
    }
    if (t >= stops.back().t) {
        return stops.back().color;
    }
    for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
        if (t >= stops[i].t && t <= stops[i + 1].t) {
            const float span = std::max(stops[i + 1].t - stops[i].t, 1e-5f);
            const float alpha = (t - stops[i].t) / span;
            return glm::mix(stops[i].color, stops[i + 1].color, alpha);
        }
    }
    return stops.back().color;
}

ParticleInstance SpawnOne(ParticleEmitterComponent& em, const forge::math::Vec3& origin) {
    ParticleInstance p;
    const float r1 = NextRand01(em.rngState);
    const float r2 = NextRand01(em.rngState);
    const float r3 = NextRand01(em.rngState);
    const float r4 = NextRand01(em.rngState);

    p.lifetime = em.lifetimeMin + (em.lifetimeMax - em.lifetimeMin) * r1;
    p.size = em.startSize * (0.8f + 0.4f * r2);
    p.rotation = r3 * 2.0f * forge::math::kPi;
    p.angularVel = (r4 * 2.0f - 1.0f) * em.angularSpeed;
    p.atlasCell = em.atlasCell;

    const float speed = em.speedMin + (em.speedMax - em.speedMin) * r2;
    const float theta = r3 * 2.0f * forge::math::kPi;

    switch (em.shape) {
    case ParticleShape::Point: {
        p.pos = origin;
        const float z = r4 * 2.0f - 1.0f;
        const float rad = std::sqrt(std::max(0.0f, 1.0f - z * z));
        p.vel = forge::math::Vec3(rad * std::cos(theta), z, rad * std::sin(theta)) * speed;
        break;
    }
    case ParticleShape::Cone: {
        const float spread = em.shapeExtents.x * r4;
        const float sinA = std::sin(spread);
        const float cosA = std::cos(spread);
        p.pos = origin + forge::math::Vec3(std::cos(theta), 0.0f, std::sin(theta)) *
                             (em.shapeExtents.z * r1);
        p.vel = forge::math::Vec3(sinA * std::cos(theta), cosA, sinA * std::sin(theta)) * speed;
        break;
    }
    case ParticleShape::Sphere: {
        const float z = r4 * 2.0f - 1.0f;
        const float rad = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const forge::math::Vec3 dir{rad * std::cos(theta), z, rad * std::sin(theta)};
        p.pos = origin + dir * (em.shapeExtents.x * r1);
        p.vel = dir * speed;
        break;
    }
    case ParticleShape::Box: {
        p.pos = origin + forge::math::Vec3((r1 * 2.0f - 1.0f) * em.shapeExtents.x,
                                           (r2 * 2.0f - 1.0f) * em.shapeExtents.y,
                                           (r3 * 2.0f - 1.0f) * em.shapeExtents.z);
        p.vel = {0.0f, speed, 0.0f};
        break;
    }
    }
    return p;
}

} // namespace

void ParticleSystem::ApplyPreset(ParticleEmitterComponent& em, ParticlePreset preset) {
    em.particles.clear();
    em.elapsed = 0.0f;
    em.accumulator = 0.0f;
    em.emitting = true;
    em.enableTrails = false;
    em.subEmitterOnDeath = false;
    em.collideWithGround = false;
    em.flipbookAnimate = false;

    switch (preset) {
    case ParticlePreset::Fire:
        em.blendMode = ParticleBlend::Additive;
        em.shape = ParticleShape::Cone;
        em.shapeExtents = {0.42f, 1.0f, 0.25f};
        em.ratePerSec = 240.0f;
        em.lifetimeMin = 0.7f;
        em.lifetimeMax = 1.4f;
        em.speedMin = 1.6f;
        em.speedMax = 3.2f;
        em.startSize = 0.75f;
        em.gravity = {0.0f, 1.8f, 0.0f};
        em.drag = 0.4f;
        em.turbulenceStrength = 1.4f;
        em.turbulenceFreq = 2.5f;
        em.atlasCell = 1;
        em.colorGradient = {{0.0f, {1.0f, 0.95f, 0.55f, 0.9f}},
                            {0.35f, {1.0f, 0.42f, 0.06f, 0.85f}},
                            {0.8f, {0.65f, 0.12f, 0.02f, 0.35f}},
                            {1.0f, {0.1f, 0.04f, 0.02f, 0.0f}}};
        em.sizeCurve = {{0.0f, 0.4f}, {0.3f, 1.15f}, {1.0f, 0.15f}};
        break;

    case ParticlePreset::Smoke:
        em.blendMode = ParticleBlend::Alpha;
        em.shape = ParticleShape::Cone;
        em.shapeExtents = {0.5f, 1.0f, 0.3f};
        em.ratePerSec = 90.0f;
        em.lifetimeMin = 1.8f;
        em.lifetimeMax = 3.2f;
        em.speedMin = 0.8f;
        em.speedMax = 1.6f;
        em.startSize = 1.2f;
        em.gravity = {0.2f, 0.6f, 0.0f};
        em.drag = 0.6f;
        em.turbulenceStrength = 0.9f;
        em.turbulenceFreq = 1.2f;
        em.atlasCell = 3;
        em.colorGradient = {{0.0f, {0.45f, 0.46f, 0.48f, 0.0f}},
                            {0.2f, {0.42f, 0.44f, 0.47f, 0.55f}},
                            {1.0f, {0.25f, 0.26f, 0.28f, 0.0f}}};
        em.sizeCurve = {{0.0f, 0.6f}, {0.5f, 1.35f}, {1.0f, 2.1f}};
        break;

    case ParticlePreset::Sparks:
        em.blendMode = ParticleBlend::Additive;
        em.shape = ParticleShape::Cone;
        em.shapeExtents = {0.85f, 1.0f, 0.1f};
        em.ratePerSec = 320.0f;
        em.lifetimeMin = 0.6f;
        em.lifetimeMax = 1.3f;
        em.speedMin = 4.5f;
        em.speedMax = 8.5f;
        em.startSize = 0.22f;
        em.gravity = {0.0f, -9.8f, 0.0f};
        em.drag = 0.15f;
        em.turbulenceStrength = 0.5f;
        em.collideWithGround = true;
        em.groundY = 0.0f;
        em.bounce = 0.55f;
        em.enableTrails = true;
        em.atlasCell = 2;
        em.colorGradient = {{0.0f, {1.0f, 0.98f, 0.8f, 1.0f}},
                            {0.4f, {1.0f, 0.62f, 0.12f, 1.0f}},
                            {1.0f, {0.9f, 0.2f, 0.02f, 0.0f}}};
        em.sizeCurve = {{0.0f, 1.0f}, {1.0f, 0.2f}};
        break;

    case ParticlePreset::Explosion:
        em.blendMode = ParticleBlend::Additive;
        em.shape = ParticleShape::Sphere;
        em.shapeExtents = {0.3f, 0.3f, 0.3f};
        em.ratePerSec = 0.0f;
        em.burstCount = 500;
        em.lifetimeMin = 0.5f;
        em.lifetimeMax = 1.4f;
        em.speedMin = 3.0f;
        em.speedMax = 11.0f;
        em.startSize = 0.9f;
        em.gravity = {0.0f, -3.5f, 0.0f};
        em.drag = 1.4f;
        em.turbulenceStrength = 2.0f;
        em.subEmitterOnDeath = true;
        em.atlasCell = 1;
        em.flipbookAnimate = true;
        em.colorGradient = {{0.0f, {1.0f, 0.98f, 0.85f, 1.0f}},
                            {0.3f, {1.0f, 0.45f, 0.08f, 0.95f}},
                            {1.0f, {0.25f, 0.08f, 0.04f, 0.0f}}};
        em.sizeCurve = {{0.0f, 0.5f}, {0.2f, 1.6f}, {1.0f, 0.4f}};
        break;

    case ParticlePreset::Rain:
        em.blendMode = ParticleBlend::Alpha;
        em.shape = ParticleShape::Box;
        em.shapeExtents = {8.0f, 0.5f, 8.0f};
        em.ratePerSec = 800.0f;
        em.lifetimeMin = 1.0f;
        em.lifetimeMax = 1.4f;
        em.speedMin = -12.0f;
        em.speedMax = -16.0f;
        em.startSize = 0.14f;
        em.gravity = {0.8f, -4.0f, 0.0f};
        em.drag = 0.0f;
        em.turbulenceStrength = 0.2f;
        em.collideWithGround = true;
        em.groundY = 0.0f;
        em.bounce = 0.15f;
        em.atlasCell = 0;
        em.colorGradient = {{0.0f, {0.72f, 0.85f, 1.0f, 0.65f}},
                            {1.0f, {0.65f, 0.78f, 0.95f, 0.25f}}};
        em.sizeCurve = {{0.0f, 1.0f}, {1.0f, 0.8f}};
        break;

    case ParticlePreset::Magic:
        em.blendMode = ParticleBlend::Additive;
        em.shape = ParticleShape::Sphere;
        em.shapeExtents = {1.2f, 1.2f, 1.2f};
        em.ratePerSec = 220.0f;
        em.lifetimeMin = 1.0f;
        em.lifetimeMax = 2.2f;
        em.speedMin = 0.4f;
        em.speedMax = 1.4f;
        em.startSize = 0.42f;
        em.gravity = {0.0f, 0.9f, 0.0f};
        em.drag = 0.5f;
        em.turbulenceStrength = 2.6f;
        em.turbulenceFreq = 2.0f;
        em.atlasCell = 2;
        em.colorGradient = {{0.0f, {0.35f, 0.95f, 1.0f, 0.0f}},
                            {0.25f, {0.45f, 0.75f, 1.0f, 1.0f}},
                            {0.7f, {0.88f, 0.35f, 1.0f, 0.85f}},
                            {1.0f, {0.5f, 0.1f, 0.9f, 0.0f}}};
        em.sizeCurve = {{0.0f, 0.2f}, {0.4f, 1.15f}, {1.0f, 0.05f}};
        break;
    }
}

void ParticleSystem::EmitBurst(ParticleEmitterComponent& emitter,
                               const forge::math::Vec3& origin,
                               std::uint32_t count) {
    const std::size_t avail =
        emitter.particles.size() < emitter.maxParticles
            ? emitter.maxParticles - emitter.particles.size()
            : 0U;
    const std::size_t toSpawn = std::min<std::size_t>(count, avail);
    emitter.particles.reserve(emitter.particles.size() + toSpawn);
    for (std::size_t i = 0; i < toSpawn; ++i) {
        emitter.particles.push_back(SpawnOne(emitter, origin));
    }
}

void ParticleSystem::Update(float dt,
                            forge::ecs::Registry& registry,
                            forge::core::JobSystem* jobs) {
    auto view = registry.View<forge::math::Transform, ParticleEmitterComponent>();
    for (auto [entity, tr, em] : view.each()) {
        em.elapsed += dt;
        const forge::math::Mat4 worldM = assets::ComputeWorldMatrix(registry, entity);
        const forge::math::Vec3 origin{worldM[3]};

        if (em.burstCount > 0) {
            EmitBurst(em, origin, em.burstCount);
            em.burstCount = 0;
        }

        if (em.emitting && em.ratePerSec > 0.0f && em.particles.size() < em.maxParticles) {
            em.accumulator += dt * em.ratePerSec;
            const std::uint32_t spawnCount = static_cast<std::uint32_t>(em.accumulator);
            em.accumulator -= static_cast<float>(spawnCount);
            EmitBurst(em, origin, spawnCount);
        }

        const std::size_t count = em.particles.size();
        if (count == 0) {
            continue;
        }

        auto updateRange = [&](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i < end; ++i) {
                auto& p = em.particles[i];
                p.age += dt;
                p.vel += em.gravity * dt;

                if (em.turbulenceStrength > 0.0f) {
                    const float tx =
                        std::sin(p.pos.y * em.turbulenceFreq + em.elapsed * 2.1f) *
                        em.turbulenceStrength;
                    const float ty =
                        std::cos(p.pos.x * em.turbulenceFreq + em.elapsed * 1.7f) *
                        em.turbulenceStrength * 0.5f;
                    const float tz =
                        std::sin(p.pos.z * em.turbulenceFreq - em.elapsed * 1.9f) *
                        em.turbulenceStrength;
                    p.vel += forge::math::Vec3(tx, ty, tz) * dt;
                }

                if (em.drag > 0.0f) {
                    p.vel *= std::max(0.0f, 1.0f - em.drag * dt);
                }

                p.pos += p.vel * dt;
                p.rotation += p.angularVel * dt;

                if (em.collideWithGround && p.pos.y < em.groundY) {
                    p.pos.y = em.groundY;
                    if (p.vel.y < 0.0f) {
                        p.vel.y = -p.vel.y * em.bounce;
                        p.vel.x *= 0.7f;
                        p.vel.z *= 0.7f;
                    }
                }
            }
        };

        if (jobs != nullptr && count >= 2048) {
            jobs->ParallelFor(count, 2048, updateRange);
        } else {
            updateRange(0, count);
        }

        // Handle trails & sub-emitters on death on main thread safely
        if (em.enableTrails || em.subEmitterOnDeath) {
            std::vector<ParticleInstance> spawned;
            for (const auto& p : em.particles) {
                if (p.isSubParticle) {
                    continue;
                }
                if (em.enableTrails && spawned.size() < 256 &&
                    em.particles.size() + spawned.size() < em.maxParticles) {
                    ParticleInstance trP = p;
                    trP.vel *= 0.1f;
                    trP.age = 0.0f;
                    trP.lifetime = 0.25f;
                    trP.size *= 0.55f;
                    trP.atlasCell = 0;
                    trP.isSubParticle = true;
                    spawned.push_back(trP);
                }
                if (em.subEmitterOnDeath && p.age >= p.lifetime && spawned.size() < 256 &&
                    em.particles.size() + spawned.size() < em.maxParticles) {
                    for (int k = 0; k < 3; ++k) {
                        ParticleInstance sub = SpawnOne(em, p.pos);
                        sub.lifetime = 0.35f;
                        sub.size *= 0.35f;
                        sub.atlasCell = 2;
                        sub.isSubParticle = true;
                        spawned.push_back(sub);
                    }
                }
            }
            if (!spawned.empty()) {
                em.particles.insert(em.particles.end(), spawned.begin(), spawned.end());
            }
        }

        std::erase_if(em.particles, [](const ParticleInstance& p) { return p.age >= p.lifetime; });
    }
}

void ParticleSystem::BuildRenderBatch(const forge::ecs::Registry& registry,
                                      const forge::math::Vec3& cameraPos,
                                      forge::render::ParticleRenderBatch& outBatch) {
    outBatch.alphaInstances.clear();
    outBatch.additiveInstances.clear();

    auto view = registry.View<ParticleEmitterComponent>();
    for (auto [entity, em] : view.each()) {
        std::vector<std::size_t> order;
        if (em.sortByDepth && em.particles.size() <= 8192) {
            order.resize(em.particles.size());
            for (std::size_t i = 0; i < order.size(); ++i) {
                order[i] = i;
            }
            std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                const forge::math::Vec3 da = em.particles[a].pos - cameraPos;
                const forge::math::Vec3 db = em.particles[b].pos - cameraPos;
                return glm::dot(da, da) > glm::dot(db, db);
            });
        }

        auto& target = (em.blendMode == ParticleBlend::Additive) ? outBatch.additiveInstances
                                                               : outBatch.alphaInstances;
        const std::size_t n = em.particles.size();
        for (std::size_t k = 0; k < n; ++k) {
            const auto& p = em.particles[order.empty() ? k : order[k]];
            const float normAge = std::clamp(p.age / std::max(p.lifetime, 0.001f), 0.0f, 1.0f);
            const float sz = p.size * EvalFloatCurve(em.sizeCurve, normAge);
            const forge::math::Vec4 col = EvalColorGradient(em.colorGradient, normAge);

            const std::uint8_t cell =
                em.flipbookAnimate ? static_cast<std::uint8_t>(std::min(3, int(normAge * 4.0f)))
                                   : p.atlasCell;
            const float u0 = (cell % 2U) * 0.5f;
            const float v0 = (cell / 2U) * 0.5f;

            target.push_back({{p.pos.x, p.pos.y, p.pos.z, sz}, col, {u0, v0, 0.5f, p.rotation}});
        }
    }
}

void ParticleSystem::Render2D(const forge::ecs::Registry& registry,
                              forge::render::SpriteBatch2D& batch) {
    auto view = registry.View<ParticleEmitterComponent>();
    for (auto [entity, em] : view.each()) {
        for (const auto& p : em.particles) {
            const float normAge = std::clamp(p.age / std::max(p.lifetime, 0.001f), 0.0f, 1.0f);
            const float sz = p.size * EvalFloatCurve(em.sizeCurve, normAge);
            const forge::math::Vec4 col = EvalColorGradient(em.colorGradient, normAge);
            batch.DrawQuad(p.pos.x - sz * 0.5f, p.pos.y - sz * 0.5f, sz, sz, col);
        }
    }
}

} // namespace forge::gameplay
