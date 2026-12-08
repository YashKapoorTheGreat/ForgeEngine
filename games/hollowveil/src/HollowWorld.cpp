#include "hollowveil/HollowWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"
#include "forge/gameplay/Particles.hpp"

#include <algorithm>
#include <cmath>

namespace hollowveil {

namespace {

constexpr float kPlayerHalfW = 0.34f;
constexpr float kPlayerHalfH = 0.68f;
constexpr float kGravity = -34.0f;
constexpr float kMaxFall = -18.5f;

bool AabbOverlap(float ax, float ay, float ahw, float ahh,
                 float bx, float by, float bhw, float bhh) {
    return std::abs(ax - bx) < (ahw + bhw) && std::abs(ay - by) < (ahh + bhh);
}

} // namespace

void HollowWorld::AttachRenderer(forge::render::Renderer* renderer) {
    m_renderer = renderer;
    if (m_renderer != nullptr) {
        m_renderer->UploadMaterial("hollow:cavern", CreateCavernMaterial());
        m_renderer->UploadMesh("hollow:parallax", BuildParallaxCavernMesh());
        m_renderer->UploadMesh("hollow:knight", BuildKnightMesh());
        m_renderer->UploadMesh("hollow:slash", BuildSlashArcMesh());
        m_renderer->UploadMesh("hollow:bench", BuildBenchMesh());
        m_renderer->UploadMesh("hollow:relic_wall",
                               BuildRelicPedestalMesh({0.30f, 0.96f, 0.68f, 1.0f}));
        m_renderer->UploadMesh("hollow:relic_wings",
                               BuildRelicPedestalMesh({0.42f, 0.86f, 1.0f, 1.0f}));
        m_renderer->UploadMesh("hollow:enemy_crawler", BuildEnemyMesh(0));
        m_renderer->UploadMesh("hollow:enemy_buzzer", BuildEnemyMesh(1));
        m_renderer->UploadMesh("hollow:enemy_sentinel", BuildEnemyMesh(2));
        m_renderer->UploadMesh("hollow:enemy_boss", BuildEnemyMesh(3));
        m_renderer->UploadMesh("hollow:orb", BuildOrbMesh({1.0f, 0.36f, 0.24f, 1.0f}, 0.28f));

        forge::assets::MeshData gateMesh;
        for (int i = 0; i < 10; ++i) {
            const float cy = 0.5f + static_cast<float>(i);
            const forge::math::Vec3 c{0.5f, cy, 0.0f};
            const forge::math::Vec3 h{0.46f, 0.48f, 0.85f};
            const std::uint32_t base = static_cast<std::uint32_t>(gateMesh.vertices.size());
            const forge::math::Vec3 normals[6] = {
                {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
            const forge::math::Vec3 tangents[6] = {
                {1, 0, 0}, {-1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};
            const forge::math::Vec3 bitangents[6] = {
                {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
            for (int f = 0; f < 6; ++f) {
                const std::uint32_t b = base + static_cast<std::uint32_t>(f * 4);
                const auto n = normals[f];
                const auto t = tangents[f];
                const auto bv = bitangents[f];
                for (int vi = 0; vi < 4; ++vi) {
                    const float sx = (vi == 1 || vi == 2) ? 1.0f : -1.0f;
                    const float sy = (vi >= 2) ? 1.0f : -1.0f;
                    forge::assets::Vertex v;
                    v.position = c + (n + t * sx + bv * sy) * h;
                    v.normal = n;
                    v.color = {0.68f, 0.22f, 0.28f, 1.0f};
                    gateMesh.vertices.push_back(v);
                }
                gateMesh.indices.insert(gateMesh.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
            }
        }
        gateMesh.ComputeTangents();
        gateMesh.RecalculateBounds();
        m_renderer->UploadMesh("hollow:boss_gate", gateMesh);
    }
}

void HollowWorld::StartSession(const HollowSaveData& save, bool attractMode) {
    Shutdown();

    m_attractMode = attractMode;
    m_gameOver = false;
    m_victory = false;
    m_tilemap = BuildHollowveilTilemap();

    m_maxMasks = save.maxMasks;
    m_masks = m_maxMasks;
    m_soul = 34;
    m_runTime = 0.0f;
    m_bossLocked = false;
    m_bossDead = false;
    m_bossMaxHp = 24;
    m_bossHp = m_bossMaxHp;

    // Spawn at saved bench (Zone 0 -> x=9, Zone 2 -> x=101)
    if (save.benchZone >= 2) {
        m_playerX = 101.0f;
        m_playerY = 10.0f;
    } else {
        m_playerX = 9.0f;
        m_playerY = 6.0f;
    }
    m_velX = 0.0f;
    m_velY = 0.0f;
    m_facing = 1;
    m_grounded = true;
    m_wallSliding = false;
    m_wallDir = 0;
    m_coyoteTimer = 0.11f;
    m_jumpBufferTimer = 0.0f;
    m_doubleJumpAvail = true;
    m_dashTimer = 0.0f;
    m_dashCooldown = 0.0f;
    m_dashAvailInAir = true;
    m_slashTimer = 0.0f;
    m_slashCooldown = 0.0f;
    m_slashHitThisSwing = false;
    m_invulnTimer = 0.0f;
    m_hitStopTimer = 0.0f;
    m_shakeTimer = 0.0f;
    m_nearBench = false;
    m_visitedZones = {true, false, false, false};
    m_visitedZones[static_cast<std::size_t>(ZoneForWorldX(m_playerX))] = true;
    m_banners.clear();

    m_camX = m_playerX + 1.5f;
    m_camY = m_playerY + 2.4f;

    BuildWorldEntities(save);
}

void HollowWorld::Shutdown() {
    m_enemies.clear();
    m_orbs.clear();
    m_registry = forge::ecs::Registry{};
    m_sunEntity = forge::ecs::kNullEntity;
    m_lanternEntity = forge::ecs::kNullEntity;
    m_playerEntity = forge::ecs::kNullEntity;
    m_slashEntity = forge::ecs::kNullEntity;
    m_bench1Entity = forge::ecs::kNullEntity;
    m_bench2Entity = forge::ecs::kNullEntity;
    m_wallRelicEntity = forge::ecs::kNullEntity;
    m_wingsRelicEntity = forge::ecs::kNullEntity;
    m_bossGateEntity = forge::ecs::kNullEntity;
    m_burstEmitter = forge::ecs::kNullEntity;
    m_dashEmitter = forge::ecs::kNullEntity;
}

void HollowWorld::BuildWorldEntities(const HollowSaveData& save) {
    if (m_renderer != nullptr) {
        m_renderer->UploadMesh("hollow:tilemap", BuildTilemapGeometry(m_tilemap, false));
    }

    // Subterranean ambient key backlight + rim light
    m_sunEntity = m_registry.Create();
    {
        forge::math::Transform lt;
        lt.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.22f, -0.58f, -0.78f)),
                                      forge::math::Vec3(0.0f, 1.0f, 0.0f));
        m_registry.Emplace<forge::math::Transform>(m_sunEntity, lt);
        forge::assets::LightComponent lc;
        lc.type = forge::assets::LightType::Directional;
        lc.color = {0.42f, 0.62f, 0.88f};
        lc.intensity = 2.0f;
        lc.castShadow = true;
        m_registry.Emplace<forge::assets::LightComponent>(m_sunEntity, lc);
    }

    // Player aura lantern point light
    m_lanternEntity = m_registry.Create();
    {
        m_registry.Emplace<forge::math::Transform>(m_lanternEntity,
                                                   forge::math::Transform{{m_playerX, m_playerY + 1.2f, 1.6f}});
        forge::assets::LightComponent pl;
        pl.type = forge::assets::LightType::Point;
        pl.color = {0.72f, 0.90f, 1.0f};
        pl.intensity = 10.5f;
        pl.range = 14.0f;
        m_registry.Emplace<forge::assets::LightComponent>(m_lanternEntity, pl);
    }

    // Cavern back pillars + tilemap mesh
    if (m_renderer != nullptr) {
        auto bgEnt = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(bgEnt);
        forge::assets::MeshRendererComponent bmr;
        bmr.meshPath = "hollow:parallax";
        bmr.materialPreset = "hollow:cavern";
        bmr.roughness = 0.88f;
        bmr.castShadow = false;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(bgEnt, std::move(bmr));

        auto tmEnt = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(tmEnt);
        forge::assets::MeshRendererComponent tmr;
        tmr.meshPath = "hollow:tilemap";
        tmr.materialPreset = "hollow:cavern";
        tmr.roughness = 0.72f;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(tmEnt, std::move(tmr));

        // Benches + Warm Sanctuary Point Lights
        auto addBench = [&](float bx, float by) {
            auto be = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(be, forge::math::Transform{{bx, by, 0.0f}});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "hollow:bench";
            mr.metallic = 0.45f;
            mr.roughness = 0.35f;
            mr.emissiveColor = {0.22f, 0.14f, 0.04f};
            m_registry.Emplace<forge::assets::MeshRendererComponent>(be, std::move(mr));

            auto le = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(le, forge::math::Transform{{bx + 1.15f, by + 2.3f, 0.8f}});
            forge::assets::LightComponent pl;
            pl.type = forge::assets::LightType::Point;
            pl.color = {1.0f, 0.76f, 0.36f};
            pl.intensity = 14.0f;
            pl.range = 13.0f;
            m_registry.Emplace<forge::assets::LightComponent>(le, pl);
            return be;
        };
        m_bench1Entity = addBench(9.0f, 6.0f);
        m_bench2Entity = addBench(101.0f, 10.0f);

        // Relics
        if (!save.unlockedWallJump) {
            m_wallRelicEntity = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(m_wallRelicEntity,
                                                       forge::math::Transform{{44.0f, 22.0f, 0.0f}});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "hollow:relic_wall";
            mr.emissiveColor = {0.16f, 0.72f, 0.48f};
            m_registry.Emplace<forge::assets::MeshRendererComponent>(m_wallRelicEntity, std::move(mr));
        }
        if (!save.unlockedDoubleJump) {
            m_wingsRelicEntity = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(m_wingsRelicEntity,
                                                       forge::math::Transform{{88.5f, 23.0f, 0.0f}});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "hollow:relic_wings";
            mr.emissiveColor = {0.22f, 0.68f, 0.95f};
            m_registry.Emplace<forge::assets::MeshRendererComponent>(m_wingsRelicEntity, std::move(mr));
        }

        // Sanctum Gate (hidden underground until player triggers boss encounter)
        m_bossGateEntity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(m_bossGateEntity,
                                                   forge::math::Transform{{109.0f, -20.0f, 0.0f}});
        forge::assets::MeshRendererComponent gmr;
        gmr.meshPath = "hollow:boss_gate";
        gmr.emissiveColor = {0.38f, 0.08f, 0.12f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_bossGateEntity, std::move(gmr));

        // Ambient cavern crystal lanterns
        const float lanternXs[4] = {24.0f, 52.0f, 84.0f, 126.0f};
        const float lanternYs[4] = {15.0f, 14.0f, 17.5f, 16.5f};
        for (int i = 0; i < 4; ++i) {
            auto le = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(
                le, forge::math::Transform{{lanternXs[i], lanternYs[i], 1.5f}});
            forge::assets::LightComponent pl;
            pl.type = forge::assets::LightType::Point;
            pl.color = GetZones()[static_cast<std::size_t>(i)].accentColor;
            pl.intensity = 12.0f;
            pl.range = 18.0f;
            m_registry.Emplace<forge::assets::LightComponent>(le, pl);
        }
    }

    // Knight Hero + Slash Arc
    m_playerEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_playerEntity,
                                               forge::math::Transform{{m_playerX, m_playerY, 0.0f}});
    if (m_renderer != nullptr) {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "hollow:knight";
        mr.metallic = 0.25f;
        mr.roughness = 0.38f;
        mr.emissiveColor = {0.08f, 0.12f, 0.18f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_playerEntity, std::move(mr));
    }

    m_slashEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_slashEntity,
                                               forge::math::Transform{{0.0f, -60.0f, 0.0f}});
    if (m_renderer != nullptr) {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "hollow:slash";
        mr.castShadow = false;
        mr.emissiveColor = {0.55f, 0.92f, 1.0f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_slashEntity, std::move(mr));
    }

    // Particle Emitters
    m_burstEmitter = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_burstEmitter);
    {
        forge::gameplay::ParticleEmitterComponent em;
        forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Sparks);
        em.emitting = false;
        em.ratePerSec = 0.0f;
        em.burstCount = 0;
        em.startSize = 0.22f;
        m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter, std::move(em));
    }

    m_dashEmitter = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_dashEmitter);
    {
        forge::gameplay::ParticleEmitterComponent em;
        forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Magic);
        em.emitting = false;
        em.ratePerSec = 95.0f;
        em.startSize = 0.26f;
        m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_dashEmitter, std::move(em));
    }

    // Populate Cavern Enemies across Zones 0-3
    SpawnEnemy(EnemyKind::Crawler, 19.0f, 6.0f, 14.0f, 26.0f, 3);
    SpawnEnemy(EnemyKind::Crawler, 31.0f, 6.0f, 28.0f, 34.0f, 3);
    SpawnEnemy(EnemyKind::Buzzer, 50.0f, 11.5f, 44.0f, 58.0f, 3);
    SpawnEnemy(EnemyKind::Crawler, 58.0f, 5.0f, 55.0f, 63.0f, 4);
    SpawnEnemy(EnemyKind::Buzzer, 43.0f, 16.0f, 38.0f, 46.0f, 3);
    SpawnEnemy(EnemyKind::Sentinel, 88.0f, 10.0f, 86.0f, 97.0f, 7);
    SpawnEnemy(EnemyKind::Buzzer, 89.0f, 25.0f, 84.0f, 94.0f, 3);
    SpawnEnemy(EnemyKind::WardenBoss, 132.0f, 8.0f, 111.0f, 140.0f, m_bossMaxHp);
}

void HollowWorld::SpawnEnemy(EnemyKind kind, float x, float y, float minX, float maxX, int hp) {
    EnemyRec e;
    e.kind = kind;
    e.pos = {x, y};
    e.patrolMinX = minX;
    e.patrolMaxX = maxX;
    e.hp = hp;
    e.maxHp = hp;
    e.facing = -1;

    switch (kind) {
    case EnemyKind::Crawler:
        e.halfW = 0.42f;
        e.halfH = 0.34f;
        e.vel = {-2.2f, 0.0f};
        break;
    case EnemyKind::Buzzer:
        e.halfW = 0.36f;
        e.halfH = 0.34f;
        break;
    case EnemyKind::Sentinel:
        e.halfW = 0.52f;
        e.halfH = 0.92f;
        e.vel = {-2.6f, 0.0f};
        break;
    case EnemyKind::WardenBoss:
        e.halfW = 0.78f;
        e.halfH = 1.45f;
        e.actionTimer = 1.1f;
        break;
    }

    if (m_renderer != nullptr) {
        e.entity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(e.entity, forge::math::Transform{{x, y, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        switch (kind) {
        case EnemyKind::Crawler: mr.meshPath = "hollow:enemy_crawler"; break;
        case EnemyKind::Buzzer: mr.meshPath = "hollow:enemy_buzzer"; break;
        case EnemyKind::Sentinel: mr.meshPath = "hollow:enemy_sentinel"; break;
        case EnemyKind::WardenBoss:
            mr.meshPath = "hollow:enemy_boss";
            mr.emissiveColor = {0.26f, 0.05f, 0.08f};
            break;
        }
        m_registry.Emplace<forge::assets::MeshRendererComponent>(e.entity, std::move(mr));
    }

    m_enemies.push_back(e);
}

HollowFrameEvents HollowWorld::Step(float dt,
                                    const HollowInput& input,
                                    HollowSaveData& save,
                                    forge::core::JobSystem& jobs) {
    HollowFrameEvents ev;
    if (m_gameOver || m_victory) {
        forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);
        return ev;
    }

    m_runTime += dt;

    for (auto& b : m_banners) {
        b.age += dt;
    }
    while (!m_banners.empty() && m_banners.front().age >= m_banners.front().duration) {
        m_banners.pop_front();
    }

    if (m_shakeTimer > 0.0f) {
        m_shakeTimer = std::max(0.0f, m_shakeTimer - dt);
    }

    if (m_hitStopTimer > 0.0f) {
        m_hitStopTimer = std::max(0.0f, m_hitStopTimer - dt);
        forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);
        return ev;
    }

    m_invulnTimer = std::max(0.0f, m_invulnTimer - dt);
    m_dashCooldown = std::max(0.0f, m_dashCooldown - dt);
    m_slashCooldown = std::max(0.0f, m_slashCooldown - dt);
    m_slashTimer = std::max(0.0f, m_slashTimer - dt);

    // Attract mode gently idles the knight looking around Bench #1
    if (m_attractMode) {
        if (m_registry.Valid(m_lanternEntity)) {
            auto& lt = m_registry.Get<forge::math::Transform>(m_lanternEntity);
            lt.position = {m_playerX + std::sin(m_runTime * 1.4f) * 0.4f, m_playerY + 1.4f, 1.6f};
        }
        forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);
        return ev;
    }

    // Track zone discovery
    const int curZ = CurrentZone();
    const auto zIdx = static_cast<std::size_t>(curZ);
    if (!m_visitedZones[zIdx]) {
        m_visitedZones[zIdx] = true;
        AddBanner(GetZones()[zIdx].name, GetZones()[zIdx].accentColor);
    }

    // Cooldown timers
    m_coyoteTimer = m_grounded ? 0.11f : std::max(0.0f, m_coyoteTimer - dt);
    if (input.jumpPressed) {
        m_jumpBufferTimer = 0.12f;
    } else {
        m_jumpBufferTimer = std::max(0.0f, m_jumpBufferTimer - dt);
    }

    // Dash Trigger
    if (input.dashPressed && m_dashCooldown <= 0.0f && (m_grounded || m_dashAvailInAir)) {
        m_dashTimer = 0.155f;
        m_dashCooldown = 0.60f;
        if (!m_grounded) {
            m_dashAvailInAir = false;
        }
        if (m_wallSliding && m_wallDir != 0) {
            m_facing = -m_wallDir;
        }
        m_velY = 0.0f;
        m_velX = static_cast<float>(m_facing) * 21.5f;
        m_invulnTimer = std::max(m_invulnTimer, 0.16f);
        ev.dashed = true;
        SpawnBurst({m_playerX, m_playerY + 0.65f, 0.1f}, {0.35f, 0.85f, 1.0f, 1.0f}, 14, 4.5f);
    }

    if (m_dashTimer > 0.0f) {
        m_dashTimer = std::max(0.0f, m_dashTimer - dt);
        m_velX = static_cast<float>(m_facing) * 21.5f;
        m_velY = 0.0f;
    } else {
        float moveDir = 0.0f;
        if (input.left) moveDir -= 1.0f;
        if (input.right) moveDir += 1.0f;
        if (moveDir != 0.0f) {
            m_facing = (moveDir > 0.0f) ? 1 : -1;
        }
        const float targetVx = moveDir * 9.8f;
        const float accel = m_grounded ? 78.0f : 56.0f;
        if (m_velX < targetVx) {
            m_velX = std::min(targetVx, m_velX + accel * dt);
        } else if (m_velX > targetVx) {
            m_velX = std::max(targetVx, m_velX - accel * dt);
        }

        // Gravity + Wall Slide
        if (m_wallSliding && m_velY < 0.0f && save.unlockedWallJump) {
            m_velY = std::max(-3.6f, m_velY + kGravity * 0.45f * dt);
        } else {
            m_velY = std::max(kMaxFall, m_velY + kGravity * dt);
        }

        // Jump: Ground/Coyote -> Wall Jump -> Monarch Wings Double Jump
        if (m_jumpBufferTimer > 0.0f) {
            if (m_coyoteTimer > 0.0f) {
                m_velY = 14.4f;
                m_grounded = false;
                m_coyoteTimer = 0.0f;
                m_jumpBufferTimer = 0.0f;
                ev.jumped = true;
            } else if (m_wallSliding && save.unlockedWallJump && m_wallDir != 0) {
                m_velY = 13.8f;
                m_velX = static_cast<float>(-m_wallDir) * 10.6f;
                m_facing = -m_wallDir;
                m_wallSliding = false;
                m_jumpBufferTimer = 0.0f;
                m_doubleJumpAvail = true;
                m_dashAvailInAir = true;
                ev.jumped = true;
                SpawnBurst({m_playerX + static_cast<float>(m_wallDir) * 0.35f, m_playerY + 0.6f, 0.1f},
                           {0.82f, 0.90f, 1.0f, 1.0f}, 10, 3.6f);
            } else if (m_doubleJumpAvail && save.unlockedDoubleJump) {
                m_velY = 13.6f;
                m_doubleJumpAvail = false;
                m_jumpBufferTimer = 0.0f;
                ev.doubleJumped = true;
                SpawnBurst({m_playerX, m_playerY + 0.25f, 0.1f}, {0.55f, 0.92f, 1.0f, 1.0f}, 16, 4.4f);
            }
        }

        // Variable jump cut
        if (!input.jumpHeld && m_velY > 4.5f) {
            m_velY -= 38.0f * dt;
        }
    }

    // Move & Tile Collide
    MoveAndCollide(dt, input.down);

    // Focus Heal (33 Soul -> +1 Mask)
    if (input.healPressed && m_grounded && m_soul >= 33 && m_masks < m_maxMasks) {
        m_soul -= 33;
        m_masks += 1;
        ev.healed = true;
        AddBanner("FOCUS +1 MASK", {0.42f, 0.95f, 1.0f, 1.0f});
        SpawnBurst({m_playerX, m_playerY + 0.7f, 0.2f}, {0.72f, 0.96f, 1.0f, 1.0f}, 24, 5.2f);
    }

    // Slash Trigger
    if (input.slashPressed && m_slashCooldown <= 0.0f) {
        m_slashCooldown = save.HasCharm(CharmId::Quickstrike) ? 0.17f : 0.28f;
        m_slashTimer = 0.12f;
        m_slashHitThisSwing = false;
        if (input.up) {
            m_slashDir = SlashDir::Up;
        } else if (input.down && !m_grounded) {
            m_slashDir = SlashDir::Down;
        } else {
            m_slashDir = SlashDir::Forward;
        }
        ev.slashed = true;
    }

    // Active Slash Hitbox (Enemies + Spike Pogo)
    if (m_slashTimer > 0.0f) {
        const float reach = save.HasCharm(CharmId::Longblade) ? 2.15f : 1.58f;
        float sx = m_playerX;
        float sy = m_playerY + kPlayerHalfH;
        float shw = 0.85f;
        float shh = 0.65f;
        if (m_slashDir == SlashDir::Forward) {
            sx += static_cast<float>(m_facing) * (reach * 0.65f);
            shw = reach * 0.62f;
            shh = 0.78f;
        } else if (m_slashDir == SlashDir::Up) {
            sy += reach * 0.68f;
            shw = 0.88f;
            shh = reach * 0.62f;
        } else {
            sy -= reach * 0.62f;
            shw = 0.88f;
            shh = reach * 0.62f;
        }

        // Spike Pogo Bounce
        if (!m_slashHitThisSwing && m_slashDir == SlashDir::Down && IsSpikeAtAABB(sx, sy, shw, shh)) {
            m_slashHitThisSwing = true;
            m_velY = save.HasCharm(CharmId::VanguardShell) ? 14.5f : 12.8f;
            m_doubleJumpAvail = true;
            m_dashAvailInAir = true;
            ev.pogoBounced = true;
            SpawnBurst({sx, sy, 0.2f}, {0.95f, 0.95f, 1.0f, 1.0f}, 14, 5.0f);
        }

        // Enemy Hits
        if (!m_slashHitThisSwing) {
            for (auto& en : m_enemies) {
                if (!en.alive) continue;
                if (AabbOverlap(sx, sy, shw, shh, en.pos.x, en.pos.y + en.halfH, en.halfW, en.halfH)) {
                    m_slashHitThisSwing = true;
                    en.hp -= 1;
                    en.hitFlash = 0.14f;
                    if (en.kind != EnemyKind::WardenBoss) {
                        en.vel.x = static_cast<float>(m_facing) * 6.5f;
                    }
                    const int soulGain = save.HasCharm(CharmId::SoulCatcher) ? 17 : 11;
                    m_soul = std::min(100, m_soul + soulGain);
                    m_hitStopTimer = 0.042f;
                    m_shakeTimer = 0.12f;
                    m_shakeAmp = 0.18f;
                    ev.hitEnemy = true;

                    if (m_slashDir == SlashDir::Down) {
                        m_velY = save.HasCharm(CharmId::VanguardShell) ? 14.5f : 12.8f;
                        m_doubleJumpAvail = true;
                        m_dashAvailInAir = true;
                        ev.pogoBounced = true;
                    }

                    SpawnBurst({en.pos.x, en.pos.y + en.halfH, 0.25f},
                               {0.82f, 0.96f, 1.0f, 1.0f}, 18, 6.2f);

                    if (en.kind == EnemyKind::WardenBoss) {
                        m_bossHp = std::max(0, en.hp);
                    }
                    if (en.hp <= 0) {
                        en.alive = false;
                        if (m_registry.Valid(en.entity)) {
                            m_registry.Destroy(en.entity);
                            en.entity = forge::ecs::kNullEntity;
                        }
                        if (en.kind == EnemyKind::WardenBoss) {
                            save.shards += 250;
                            save.bossDefeated = true;
                            if (save.bestClearSeconds <= 0.0f || m_runTime < save.bestClearSeconds) {
                                save.bestClearSeconds = m_runTime;
                            }
                            m_bossDead = true;
                            m_bossLocked = false;
                            m_victory = true;
                            ev.bossDefeated = true;
                            AddBanner("WARDEN VANQUISHED! +250 SHARDS", {1.0f, 0.86f, 0.24f, 1.0f});
                            SpawnBurst({en.pos.x, en.pos.y + 1.4f, 0.4f},
                                       {1.0f, 0.86f, 0.28f, 1.0f}, 48, 9.0f);
                        } else {
                            const int drop = (en.kind == EnemyKind::Sentinel) ? 35 : 15;
                            save.shards += drop;
                            SpawnBurst({en.pos.x, en.pos.y + en.halfH, 0.2f},
                                       {0.98f, 0.84f, 0.26f, 1.0f}, 24, 5.8f);
                        }
                    }
                    break;
                }
            }
        }
    }

    // Relic Pickups
    if (!save.unlockedWallJump &&
        AabbOverlap(m_playerX, m_playerY + kPlayerHalfH, kPlayerHalfW, kPlayerHalfH, 44.0f, 22.8f,
                    0.85f, 1.1f)) {
        save.unlockedWallJump = true;
        ev.relicUnlocked = true;
        if (m_registry.Valid(m_wallRelicEntity)) {
            m_registry.Destroy(m_wallRelicEntity);
            m_wallRelicEntity = forge::ecs::kNullEntity;
        }
        AddBanner("MANTIS CLAW ACQUIRED! (WALL JUMP)", {0.32f, 0.98f, 0.68f, 1.0f});
        SpawnBurst({44.0f, 22.8f, 0.2f}, {0.32f, 0.98f, 0.68f, 1.0f}, 36, 7.2f);
    }
    if (!save.unlockedDoubleJump &&
        AabbOverlap(m_playerX, m_playerY + kPlayerHalfH, kPlayerHalfW, kPlayerHalfH, 88.5f, 23.8f,
                    0.85f, 1.1f)) {
        save.unlockedDoubleJump = true;
        ev.relicUnlocked = true;
        if (m_registry.Valid(m_wingsRelicEntity)) {
            m_registry.Destroy(m_wingsRelicEntity);
            m_wingsRelicEntity = forge::ecs::kNullEntity;
        }
        AddBanner("MONARCH WINGS ACQUIRED! (DOUBLE JUMP)", {0.36f, 0.90f, 1.0f, 1.0f});
        SpawnBurst({88.5f, 23.8f, 0.2f}, {0.36f, 0.90f, 1.0f, 1.0f}, 36, 7.2f);
    }

    // Sanctuary Benches
    const bool nearB1 = (std::abs(m_playerX - 9.0f) < 1.6f && std::abs(m_playerY - 6.0f) < 1.4f);
    const bool nearB2 = (std::abs(m_playerX - 101.0f) < 1.6f && std::abs(m_playerY - 10.0f) < 1.4f);
    m_nearBench = nearB1 || nearB2;
    if (m_nearBench && input.interactPressed) {
        m_masks = m_maxMasks;
        save.benchZone = nearB2 ? 2 : 0;
        ev.restedBench = true;
        AddBanner("RESTED AT BENCH (PROGRESS SAVED)", {1.0f, 0.82f, 0.34f, 1.0f});
        SpawnBurst({m_playerX, m_playerY + 0.5f, 0.2f}, {1.0f, 0.80f, 0.32f, 1.0f}, 24, 4.5f);
    }

    // Sanctum Boss Gate Lock Trigger
    if (!m_bossDead && !m_bossLocked && m_playerX >= 113.5f) {
        m_bossLocked = true;
        AddBanner("WARDEN OF HOLLOWVEIL", {1.0f, 0.38f, 0.28f, 1.0f});
    }
    if (m_registry.Valid(m_bossGateEntity)) {
        auto& gt = m_registry.Get<forge::math::Transform>(m_bossGateEntity);
        gt.position = {109.0f, m_bossLocked ? 7.5f : -22.0f, 0.0f};
    }

    // Update Enemies + Boss AI
    for (auto& en : m_enemies) {
        if (!en.alive) continue;
        en.hitFlash = std::max(0.0f, en.hitFlash - dt);

        if (en.kind == EnemyKind::Crawler) {
            en.pos.x += en.vel.x * dt;
            if (en.pos.x <= en.patrolMinX) {
                en.pos.x = en.patrolMinX;
                en.vel.x = 2.2f;
                en.facing = 1;
            } else if (en.pos.x >= en.patrolMaxX) {
                en.pos.x = en.patrolMaxX;
                en.vel.x = -2.2f;
                en.facing = -1;
            }
        } else if (en.kind == EnemyKind::Buzzer) {
            const float dx = m_playerX - en.pos.x;
            const float dy = (m_playerY + 0.8f) - en.pos.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 12.0f && d > 0.2f) {
                en.vel.x = (dx / d) * 3.1f;
                en.vel.y = (dy / d) * 2.4f;
                en.facing = (dx >= 0.0f) ? 1 : -1;
            } else {
                en.vel.x = std::sin(m_runTime * 1.5f) * 1.4f;
                en.vel.y = std::cos(m_runTime * 2.2f) * 0.9f;
            }
            en.pos.x = std::clamp(en.pos.x + en.vel.x * dt, en.patrolMinX, en.patrolMaxX);
            en.pos.y = std::clamp(en.pos.y + en.vel.y * dt, 7.0f, 34.0f);
        } else if (en.kind == EnemyKind::Sentinel) {
            const float dx = m_playerX - en.pos.x;
            if (std::abs(dx) < 10.0f && std::abs(m_playerY - en.pos.y) < 3.0f) {
                en.facing = (dx >= 0.0f) ? 1 : -1;
                en.vel.x = static_cast<float>(en.facing) * 3.6f;
            } else {
                if (en.pos.x <= en.patrolMinX) en.vel.x = 2.4f;
                if (en.pos.x >= en.patrolMaxX) en.vel.x = -2.4f;
                en.facing = (en.vel.x >= 0.0f) ? 1 : -1;
            }
            en.pos.x = std::clamp(en.pos.x + en.vel.x * dt, en.patrolMinX, en.patrolMaxX);
        } else if (en.kind == EnemyKind::WardenBoss) {
            if (m_bossLocked) {
                en.bossPhase = (en.hp <= (en.maxHp / 2)) ? 2 : 1;
                en.actionTimer -= dt;
                if (en.actionTimer <= 0.0f) {
                    const float dx = m_playerX - en.pos.x;
                    en.facing = (dx >= 0.0f) ? 1 : -1;
                    if (en.bossTriggered) {
                        // Fire Void Orbs
                        const int orbCount = (en.bossPhase == 2) ? 3 : 2;
                        for (int oi = 0; oi < orbCount; ++oi) {
                            VoidOrbRec orb;
                            orb.pos = {en.pos.x + static_cast<float>(en.facing) * 0.9f, en.pos.y + 1.4f};
                            const float spread =
                                (static_cast<float>(oi) - static_cast<float>(orbCount - 1) * 0.5f) * 2.2f;
                            orb.vel = {static_cast<float>(en.facing) * (en.bossPhase == 2 ? 10.5f : 8.5f),
                                       spread};
                            if (m_renderer != nullptr) {
                                orb.entity = m_registry.Create();
                                m_registry.Emplace<forge::math::Transform>(
                                    orb.entity, forge::math::Transform{{orb.pos.x, orb.pos.y, 0.0f}});
                                forge::assets::MeshRendererComponent omr;
                                omr.meshPath = "hollow:orb";
                                omr.castShadow = false;
                                omr.emissiveColor = {1.0f, 0.34f, 0.22f};
                                m_registry.Emplace<forge::assets::MeshRendererComponent>(orb.entity,
                                                                                         std::move(omr));
                            }
                            m_orbs.push_back(orb);
                        }
                        en.vel.x = 0.0f;
                        en.vel.y = (en.bossPhase == 2) ? 12.5f : 9.0f;
                    } else {
                        // Dash Lunge across Sanctum Vault
                        en.vel.x = static_cast<float>(en.facing) * (en.bossPhase == 2 ? 14.5f : 11.5f);
                    }
                    en.bossTriggered = !en.bossTriggered;
                    en.actionTimer = (en.bossPhase == 2) ? 0.95f : 1.35f;
                }
                en.vel.y += kGravity * dt;
                en.pos.x = std::clamp(en.pos.x + en.vel.x * dt, en.patrolMinX, en.patrolMaxX);
                en.pos.y += en.vel.y * dt;
                if (en.pos.y <= 8.0f) {
                    en.pos.y = 8.0f;
                    en.vel.y = 0.0f;
                }
                en.vel.x *= std::exp(-dt * 2.4f);
            }
        }

        if (m_registry.Valid(en.entity)) {
            auto& et = m_registry.Get<forge::math::Transform>(en.entity);
            et.position = {en.pos.x, en.pos.y, 0.0f};
            et.rotation =
                glm::angleAxis(en.facing > 0 ? 0.0f : 3.14159265f, forge::math::Vec3(0.0f, 1.0f, 0.0f));
        }

        // Player contact damage
        if (m_invulnTimer <= 0.0f &&
            AabbOverlap(m_playerX, m_playerY + kPlayerHalfH, kPlayerHalfW * 0.85f,
                        kPlayerHalfH * 0.85f, en.pos.x, en.pos.y + en.halfH, en.halfW * 0.88f,
                        en.halfH * 0.88f)) {
            m_masks -= 1;
            m_invulnTimer = save.HasCharm(CharmId::VanguardShell) ? 1.45f : 0.95f;
            m_velY = 8.2f;
            m_velX = (m_playerX < en.pos.x ? -8.5f : 8.5f);
            m_hitStopTimer = 0.055f;
            m_shakeTimer = 0.22f;
            m_shakeAmp = 0.35f;
            ev.playerDamaged = true;
            SpawnBurst({m_playerX, m_playerY + 0.7f, 0.2f}, {1.0f, 0.25f, 0.22f, 1.0f}, 20, 6.0f);
            if (m_masks <= 0) {
                m_masks = 0;
                m_gameOver = true;
            }
        }
    }

    // Update Void Orbs
    for (auto& orb : m_orbs) {
        orb.age += dt;
        orb.pos += orb.vel * dt;
        if (m_registry.Valid(orb.entity)) {
            m_registry.Get<forge::math::Transform>(orb.entity).position = {orb.pos.x, orb.pos.y, 0.0f};
        }
        if (m_invulnTimer <= 0.0f &&
            AabbOverlap(m_playerX, m_playerY + kPlayerHalfH, kPlayerHalfW, kPlayerHalfH, orb.pos.x,
                        orb.pos.y, 0.26f, 0.26f)) {
            m_masks -= 1;
            m_invulnTimer = save.HasCharm(CharmId::VanguardShell) ? 1.45f : 0.95f;
            ev.playerDamaged = true;
            orb.age = 99.0f;
            if (m_masks <= 0) {
                m_masks = 0;
                m_gameOver = true;
            }
        }
    }
    for (auto& orb : m_orbs) {
        if (orb.age >= 3.5f && m_registry.Valid(orb.entity)) {
            m_registry.Destroy(orb.entity);
            orb.entity = forge::ecs::kNullEntity;
        }
    }
    m_orbs.erase(std::remove_if(m_orbs.begin(), m_orbs.end(),
                                [](const VoidOrbRec& o) { return o.age >= 3.5f; }),
                 m_orbs.end());

    // Spike contact hazard if touching with body/feet when not pogo-bouncing
    if (m_invulnTimer <= 0.0f &&
        IsSpikeAtAABB(m_playerX, m_playerY + 0.35f, kPlayerHalfW * 0.7f, 0.28f)) {
        m_masks -= 1;
        m_invulnTimer = 1.0f;
        m_velY = 10.5f;
        ev.playerDamaged = true;
        SpawnBurst({m_playerX, m_playerY + 0.3f, 0.2f}, {1.0f, 0.35f, 0.28f, 1.0f}, 18, 5.2f);
        if (m_masks <= 0) {
            m_masks = 0;
            m_gameOver = true;
        }
    }

    // Update Knight & Slash Arc Transforms + Emitters
    if (m_registry.Valid(m_playerEntity)) {
        auto& pt = m_registry.Get<forge::math::Transform>(m_playerEntity);
        pt.position = {m_playerX, m_playerY, 0.0f};
        pt.rotation =
            glm::angleAxis(m_facing > 0 ? 0.0f : 3.14159265f, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    }
    if (m_registry.Valid(m_slashEntity)) {
        auto& st = m_registry.Get<forge::math::Transform>(m_slashEntity);
        if (m_slashTimer > 0.0f) {
            const float arcScale = save.HasCharm(CharmId::Longblade) ? 1.32f : 1.0f;
            st.scale = {arcScale, arcScale, 1.0f};
            float ang = (m_facing > 0) ? 0.0f : 3.14159265f;
            if (m_slashDir == SlashDir::Up) {
                ang = 1.5707963f;
            } else if (m_slashDir == SlashDir::Down) {
                ang = -1.5707963f;
            }
            st.position = {m_playerX, m_playerY + 0.72f, 0.25f};
            st.rotation = glm::angleAxis(ang, forge::math::Vec3(0.0f, 0.0f, 1.0f));
        } else {
            st.position = {0.0f, -60.0f, 0.0f};
        }
    }
    if (m_registry.Valid(m_lanternEntity)) {
        m_registry.Get<forge::math::Transform>(m_lanternEntity).position = {
            m_playerX, m_playerY + 1.35f, 1.8f};
    }
    if (m_registry.Valid(m_dashEmitter)) {
        auto& dtTr = m_registry.Get<forge::math::Transform>(m_dashEmitter);
        auto& dem = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_dashEmitter);
        dtTr.position = {m_playerX, m_playerY + 0.65f, 0.1f};
        dem.emitting = (m_dashTimer > 0.0f);
    }

    forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);

    // Smooth platformer camera framing
    const float targetCamX = std::clamp(m_playerX + static_cast<float>(m_facing) * 1.4f, 8.0f, 134.0f);
    const float targetCamY = std::clamp(m_playerY + 2.2f, 6.0f, 32.0f);
    const float alpha = 1.0f - std::exp(-dt * 8.5f);
    m_camX += (targetCamX - m_camX) * alpha;
    m_camY += (targetCamY - m_camY) * alpha;

    return ev;
}

bool HollowWorld::IsSolidAtGrid(int gx, int gy) const {
    const TileKind k = m_tilemap.At(gx, gy);
    if (k == TileKind::BossGate) {
        return m_bossLocked;
    }
    return k == TileKind::StoneBrick || k == TileKind::MossyFloor || k == TileKind::CrystalWall;
}

bool HollowWorld::IsPlatformAtGrid(int gx, int gy) const {
    return m_tilemap.At(gx, gy) == TileKind::OneWayPlatform;
}

bool HollowWorld::IsSpikeAtAABB(float cx, float cy, float hw, float hh) const {
    const int minX = static_cast<int>(std::floor(cx - hw));
    const int maxX = static_cast<int>(std::floor(cx + hw));
    const int minY = static_cast<int>(std::floor(cy - hh));
    const int maxY = static_cast<int>(std::floor(cy + hh));
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            if (m_tilemap.At(x, y) == TileKind::Spike) {
                return true;
            }
        }
    }
    return false;
}

void HollowWorld::MoveAndCollide(float dt, bool dropThrough) {
    // Horizontal Pass
    m_wallSliding = false;
    m_wallDir = 0;
    const float nextX = m_playerX + m_velX * dt;
    const int y0 = static_cast<int>(std::floor(m_playerY + 0.08f));
    const int y1 = static_cast<int>(std::floor(m_playerY + kPlayerHalfH * 2.0f - 0.08f));

    if (m_velX > 0.0f) {
        const int gx = static_cast<int>(std::floor(nextX + kPlayerHalfW));
        bool hit = false;
        for (int y = y0; y <= y1; ++y) {
            if (IsSolidAtGrid(gx, y)) {
                hit = true;
                break;
            }
        }
        if (hit) {
            m_playerX = static_cast<float>(gx) - kPlayerHalfW - 0.001f;
            m_velX = 0.0f;
            m_wallSliding = !m_grounded;
            m_wallDir = 1;
        } else {
            m_playerX = nextX;
        }
    } else if (m_velX < 0.0f) {
        const int gx = static_cast<int>(std::floor(nextX - kPlayerHalfW));
        bool hit = false;
        for (int y = y0; y <= y1; ++y) {
            if (IsSolidAtGrid(gx, y)) {
                hit = true;
                break;
            }
        }
        if (hit) {
            m_playerX = static_cast<float>(gx + 1) + kPlayerHalfW + 0.001f;
            m_velX = 0.0f;
            m_wallSliding = !m_grounded;
            m_wallDir = -1;
        } else {
            m_playerX = nextX;
        }
    } else {
        // Also sense adjacent walls while airborne for smooth wall jump
        const int gxR = static_cast<int>(std::floor(m_playerX + kPlayerHalfW + 0.08f));
        const int gxL = static_cast<int>(std::floor(m_playerX - kPlayerHalfW - 0.08f));
        const int gyMid = static_cast<int>(std::floor(m_playerY + kPlayerHalfH));
        if (!m_grounded && IsSolidAtGrid(gxR, gyMid)) {
            m_wallSliding = true;
            m_wallDir = 1;
        } else if (!m_grounded && IsSolidAtGrid(gxL, gyMid)) {
            m_wallSliding = true;
            m_wallDir = -1;
        }
    }

    // Vertical Pass
    const float prevBottom = m_playerY;
    const float nextY = m_playerY + m_velY * dt;
    const int x0 = static_cast<int>(std::floor(m_playerX - kPlayerHalfW + 0.05f));
    const int x1 = static_cast<int>(std::floor(m_playerX + kPlayerHalfW - 0.05f));
    m_grounded = false;

    if (m_velY <= 0.0f) {
        const int gy = static_cast<int>(std::floor(nextY));
        bool hitFloor = false;
        for (int x = x0; x <= x1; ++x) {
            if (IsSolidAtGrid(x, gy)) {
                hitFloor = true;
                break;
            }
            if (!dropThrough && IsPlatformAtGrid(x, gy) &&
                prevBottom >= static_cast<float>(gy + 1) - 0.08f) {
                hitFloor = true;
                break;
            }
        }
        if (hitFloor) {
            m_playerY = static_cast<float>(gy + 1);
            m_velY = 0.0f;
            m_grounded = true;
            m_wallSliding = false;
            m_doubleJumpAvail = true;
            m_dashAvailInAir = true;
        } else {
            m_playerY = nextY;
        }
    } else {
        const int gy = static_cast<int>(std::floor(nextY + kPlayerHalfH * 2.0f));
        bool hitCeil = false;
        for (int x = x0; x <= x1; ++x) {
            if (IsSolidAtGrid(x, gy)) {
                hitCeil = true;
                break;
            }
        }
        if (hitCeil) {
            m_playerY = static_cast<float>(gy) - kPlayerHalfH * 2.0f - 0.001f;
            m_velY = 0.0f;
        } else {
            m_playerY = nextY;
        }
    }
}

forge::render::RenderCamera HollowWorld::BuildCamera(float aspectRatio) const {
    float sx = 0.0f;
    float sy = 0.0f;
    if (m_shakeTimer > 0.0f) {
        sx = std::sin(m_runTime * 68.0f) * m_shakeAmp;
        sy = std::cos(m_runTime * 54.0f) * m_shakeAmp * 0.7f;
    }
    forge::render::RenderCamera cam;
    cam.position = {m_camX + sx, m_camY + sy, 15.5f};
    cam.view = glm::lookAt(cam.position, {m_camX + sx, m_camY + sy, 0.0f},
                           forge::math::Vec3(0.0f, 1.0f, 0.0f));
    cam.proj = forge::math::PerspectiveReversedZ(glm::radians(46.0f), std::max(0.2f, aspectRatio),
                                                 0.08f, 160.0f);
    cam.nearClip = 0.08f;
    cam.farClip = 160.0f;
    return cam;
}

forge::render::RenderSettings HollowWorld::BuildRenderSettings(bool lowPowerMode) const {
    const auto& z = GetZones()[static_cast<std::size_t>(CurrentZone())];
    forge::render::RenderSettings s;
    s.exposure = 1.05f;
    s.bloomIntensity = lowPowerMode ? 0.0f : 0.24f;
    s.ssaoStrength = lowPowerMode ? 0.0f : 0.36f;
    s.fogDensity = 0.012f;
    s.fogColor = forge::math::Vec3(z.fogColor);
    s.enableShadows = true;
    s.enableSsao = !lowPowerMode;
    s.enableBloom = !lowPowerMode;
    s.enableMsaa = !lowPowerMode;
    s.enableFxaa = true;
    return s;
}

void HollowWorld::SpawnBurst(const forge::math::Vec3& pos,
                             const forge::math::Vec4& col,
                             int count,
                             float spd) {
    if (!m_registry.Valid(m_burstEmitter)) {
        return;
    }
    auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter);
    em.speedMin = spd * 0.45f;
    em.speedMax = spd;
    em.colorGradient = {{0.0f, col}, {0.5f, col}, {1.0f, {col.r, col.g, col.b, 0.0f}}};
    forge::gameplay::ParticleSystem::EmitBurst(em, pos, static_cast<std::uint32_t>(std::max(1, count)));
}

void HollowWorld::AddBanner(const std::string& text, const forge::math::Vec4& col) {
    m_banners.push_back({text, col, 0.0f, 1.55f});
    while (m_banners.size() > 4) {
        m_banners.pop_front();
    }
}

void HollowWorld::TeleportForTest(float x, float y) {
    m_playerX = x;
    m_playerY = y;
    m_velX = 0.0f;
    m_velY = 0.0f;
    m_camX = x + 1.5f;
    m_camY = y + 2.2f;
}

void HollowWorld::GrantSoulForTest(int amount) {
    m_soul = std::clamp(amount, 0, 100);
}

void HollowWorld::DamagePlayerForTest(int masks) {
    m_masks = std::max(0, m_masks - masks);
}

int HollowWorld::AliveEnemyCount() const {
    int c = 0;
    for (const auto& e : m_enemies) {
        if (e.alive) ++c;
    }
    return c;
}

} // namespace hollowveil
