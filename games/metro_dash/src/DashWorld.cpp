#include "metro_dash/DashWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace metro_dash {

namespace {

constexpr float kBoardMaxSec = 25.0f;

forge::math::Mat4 PivotRotX(const forge::math::Vec3& pivot, float angleRad) {
    return glm::translate(forge::math::Mat4(1.0f), pivot) *
           glm::rotate(forge::math::Mat4(1.0f), angleRad, forge::math::Vec3(1.0f, 0.0f, 0.0f)) *
           glm::translate(forge::math::Mat4(1.0f), -pivot);
}

std::uint32_t NextRng(std::uint32_t& s) {
    s ^= s << 13U;
    s ^= s >> 17U;
    s ^= s << 5U;
    return s;
}

} // namespace

void DashWorld::AttachRenderer(forge::render::Renderer* renderer) {
    m_renderer = renderer;
    if (m_renderer != nullptr) {
        m_renderer->UploadMaterial("dash:track_mat", CreateTrackMaterial());
        m_renderer->UploadMesh("dash:track", BuildTrackSegmentMesh(kChunkLength));
        m_renderer->UploadMesh("dash:gantry", BuildOverheadGantryMesh());
        m_renderer->UploadMesh("dash:train_red",
                               BuildTrainCarMesh({0.68f, 0.12f, 0.08f, 1.0f},
                                                 {0.96f, 0.80f, 0.16f, 1.0f}));
        m_renderer->UploadMesh("dash:train_blue",
                               BuildTrainCarMesh({0.08f, 0.24f, 0.62f, 1.0f},
                                                 {0.92f, 0.94f, 0.96f, 1.0f}));
        m_renderer->UploadMesh("dash:train_teal",
                               BuildTrainCarMesh({0.06f, 0.42f, 0.48f, 1.0f},
                                                 {0.98f, 0.50f, 0.08f, 1.0f}));
        m_renderer->UploadMesh("dash:ramp", BuildTrainRampMesh());
        m_renderer->UploadMesh("dash:barrier_low", BuildLowBarrierMesh());
        m_renderer->UploadMesh("dash:barrier_high", BuildHighBarrierMesh());
        m_renderer->UploadMesh("dash:coin", BuildCoinMesh(0.38f));
        m_renderer->UploadMesh("dash:pw_magnet", BuildPowerupMesh(PowerupType::Magnet));
        m_renderer->UploadMesh("dash:pw_jetpack", BuildPowerupMesh(PowerupType::Jetpack));
        m_renderer->UploadMesh("dash:pw_sneakers", BuildPowerupMesh(PowerupType::Sneakers));
        m_renderer->UploadMesh("dash:pw_mult", BuildPowerupMesh(PowerupType::Multiplier));

        CharacterSpec guardSpec;
        guardSpec.jacketColor = {0.10f, 0.15f, 0.34f, 1.0f};
        guardSpec.trimColor = {0.96f, 0.78f, 0.14f, 1.0f};
        guardSpec.pantsColor = {0.06f, 0.08f, 0.14f, 1.0f};
        m_renderer->UploadMesh("dash:guard", BuildSkinnedRunnerMesh(guardSpec, 7));
    }
}

void DashWorld::StartRun(const DashSaveData& save, int charIdx, bool attractMode) {
    Shutdown();

    m_charIdx = std::clamp(charIdx, 0, kNumCharacters - 1);
    m_attractMode = attractMode;
    m_gameOver = false;
    m_bones.assign(128, forge::math::Mat4(1.0f));

    m_targetLane = 0;
    m_prevSafeLane = 0;
    m_playerX = 0.0f;
    m_playerY = 0.0f;
    m_playerZ = 0.0f;
    m_velY = 0.0f;
    m_speed = 16.5f;
    m_stridePhase = 0.0f;
    m_bankAngle = 0.0f;
    m_grounded = true;
    m_coyoteTimer = 0.1f;
    m_rollTimer = 0.0f;
    m_magnetTimer = 0.0f;
    m_jetpackTimer = 0.0f;
    m_sneakerTimer = 0.0f;
    m_multTimer = 0.0f;
    m_boardTimer = 0.0f;
    m_invulnTimer = 0.0f;
    m_guardTimer = 3.5f;
    m_jetCoinAccum = 0.0f;
    m_runTime = 0.0f;
    m_score = 0.0;
    m_runCoins = 0;
    m_rng = 0x9E3779B9u ^ static_cast<std::uint32_t>(save.coins * 131 + m_charIdx * 17);
    m_nextChunkIdx = -1;
    m_banners.clear();
    m_pendingLaneDashAudio = false;
    m_pendingJumpAudio = false;
    m_pendingRollAudio = false;

    const auto& chSpec = GetCharacters()[static_cast<std::size_t>(m_charIdx)];
    if (m_renderer != nullptr) {
        m_renderer->UploadMesh("dash:runner", BuildSkinnedRunnerMesh(chSpec, 0));
        m_renderer->UploadMesh("dash:board", BuildHoverboardMesh(chSpec.boardColor));
    }

    // Key Sunlight angled down the urban canyon tracks
    m_sunEntity = m_registry.Create();
    {
        forge::math::Transform lt;
        lt.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.36f, -0.74f, 0.56f)),
                                      forge::math::Vec3(0.0f, 1.0f, 0.0f));
        m_registry.Emplace<forge::math::Transform>(m_sunEntity, lt);
        forge::assets::LightComponent lc;
        lc.type = forge::assets::LightType::Directional;
        lc.color = {1.0f, 0.94f, 0.85f};
        lc.intensity = 3.4f;
        lc.castShadow = true;
        m_registry.Emplace<forge::assets::LightComponent>(m_sunEntity, lc);
    }

    // Dynamic accent glow light traveling with runner (highlights rails & boards)
    m_runnerLight = m_registry.Create();
    {
        m_registry.Emplace<forge::math::Transform>(m_runnerLight, forge::math::Transform{{0, 2, 0}});
        forge::assets::LightComponent pl;
        pl.type = forge::assets::LightType::Point;
        pl.color = forge::math::Vec3(chSpec.trimColor);
        pl.intensity = 6.5f;
        pl.range = 10.0f;
        m_registry.Emplace<forge::assets::LightComponent>(m_runnerLight, pl);
    }

    // Skinned Player Runner
    m_runnerEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_runnerEntity);
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "dash:runner";
        mr.metallic = 0.15f;
        mr.roughness = 0.45f;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_runnerEntity, std::move(mr));
    }

    // Hoverboard underneath runner (hidden below floor when inactive)
    m_boardEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_boardEntity, forge::math::Transform{{0, -50.0f, 0}});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "dash:board";
        mr.metallic = 0.55f;
        mr.roughness = 0.25f;
        mr.emissiveColor = forge::math::Vec3(chSpec.boardColor) * 0.35f;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_boardEntity, std::move(mr));
    }

    // Skinned Chasing Inspector Guard
    m_guardEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_guardEntity, forge::math::Transform{{0, 0, 3.6f}});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "dash:guard";
        mr.metallic = 0.18f;
        mr.roughness = 0.48f;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_guardEntity, std::move(mr));
    }

    // Continuous thruster/footstep trail emitter
    m_trailEmitter = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_trailEmitter);
    {
        forge::gameplay::ParticleEmitterComponent em;
        forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Sparks);
        em.emitting = true;
        em.ratePerSec = 28.0f;
        em.startSize = 0.16f;
        em.lifetimeMin = 0.18f;
        em.lifetimeMax = 0.38f;
        em.speedMin = 0.8f;
        em.speedMax = 2.4f;
        em.gravity = {0.0f, -2.0f, 3.0f};
        m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_trailEmitter, std::move(em));
    }

    // Shared burst emitter for coins, power-ups, and board crash saves
    m_burstEmitter = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_burstEmitter);
    {
        forge::gameplay::ParticleEmitterComponent em;
        forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Sparks);
        em.emitting = false;
        em.ratePerSec = 0.0f;
        em.burstCount = 0;
        em.lifetimeMin = 0.25f;
        em.lifetimeMax = 0.55f;
        em.startSize = 0.20f;
        m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter, std::move(em));
    }

    EnsureChunksAhead();
    m_camX = 0.0f;
    m_camY = 3.55f;
    m_camDist = 6.9f;
    UpdateBones(0.0f);
}

void DashWorld::Shutdown() {
    m_chunks.clear();
    m_obstacles.clear();
    m_pickups.clear();
    m_registry = forge::ecs::Registry{};
    m_runnerEntity = forge::ecs::kNullEntity;
    m_guardEntity = forge::ecs::kNullEntity;
    m_boardEntity = forge::ecs::kNullEntity;
    m_trailEmitter = forge::ecs::kNullEntity;
    m_burstEmitter = forge::ecs::kNullEntity;
    m_runnerLight = forge::ecs::kNullEntity;
}

void DashWorld::RequestLaneLeft() {
    if (m_gameOver) return;
    if (m_targetLane > -1) {
        m_prevSafeLane = m_targetLane;
        m_targetLane -= 1;
        m_pendingLaneDashAudio = true;
    }
}

void DashWorld::RequestLaneRight() {
    if (m_gameOver) return;
    if (m_targetLane < 1) {
        m_prevSafeLane = m_targetLane;
        m_targetLane += 1;
        m_pendingLaneDashAudio = true;
    }
}

void DashWorld::RequestJump() {
    if (m_gameOver || m_jetpackTimer > 0.0f) return;
    if (m_grounded || m_coyoteTimer > 0.0f) {
        m_velY = (m_sneakerTimer > 0.0f) ? 16.0f : 11.6f;
        m_grounded = false;
        m_coyoteTimer = 0.0f;
        m_rollTimer = 0.0f;
        m_pendingJumpAudio = true;
    }
}

void DashWorld::RequestRoll() {
    if (m_gameOver || m_jetpackTimer > 0.0f) return;
    if (m_grounded) {
        m_rollTimer = 0.65f;
    } else {
        m_velY = std::min(m_velY, -24.0f);
        m_rollTimer = 0.45f;
    }
    m_pendingRollAudio = true;
}

bool DashWorld::RequestActivateHoverboard(DashSaveData& save) {
    if (m_gameOver || m_boardTimer > 0.0f || m_jetpackTimer > 0.0f || save.hoverboards <= 0) {
        return false;
    }
    save.hoverboards -= 1;
    m_boardTimer = kBoardMaxSec;
    AddBanner("HOVERBOARD!", GetCharacters()[static_cast<std::size_t>(m_charIdx)].boardColor);
    SpawnBurst({m_playerX, m_playerY + 0.35f, m_playerZ},
               GetCharacters()[static_cast<std::size_t>(m_charIdx)].boardColor, 24, 5.5f);
    return true;
}

DashFrameEvents DashWorld::Step(float dt, const DashSaveData& save, forge::core::JobSystem& jobs) {
    DashFrameEvents ev;
    ev.dashed = m_pendingLaneDashAudio;
    ev.jumped = m_pendingJumpAudio;
    ev.rolled = m_pendingRollAudio;
    m_pendingLaneDashAudio = false;
    m_pendingJumpAudio = false;
    m_pendingRollAudio = false;

    if (!m_registry.Valid(m_runnerEntity)) {
        return ev;
    }

    if (m_gameOver) {
        forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);
        return ev;
    }

    // Attract mode autopilot dodges obstacles ahead cleanly!
    if (m_attractMode) {
        float soonestObstacleZ = -9999.0f;
        ObstacleKind soonestKind = ObstacleKind::LowBarrier;
        for (const auto& ob : m_obstacles) {
            if (!ob.cleared && ob.lane == m_targetLane && ob.zCenter < m_playerZ &&
                (m_playerZ - ob.zCenter) < 12.0f) {
                if (ob.zCenter > soonestObstacleZ) {
                    soonestObstacleZ = ob.zCenter;
                    soonestKind = ob.kind;
                }
            }
        }
        if (soonestObstacleZ > -999.0f) {
            if (soonestKind == ObstacleKind::LowBarrier) {
                RequestJump();
            } else if (soonestKind == ObstacleKind::HighBarrier) {
                RequestRoll();
            } else {
                // Switch away from train lane toward lane closer to center
                if (m_targetLane == 0) {
                    RequestLaneRight();
                } else if (m_targetLane > 0) {
                    RequestLaneLeft();
                } else {
                    RequestLaneRight();
                }
            }
        }
    }

    m_runTime += dt;
    m_speed = 16.5f + std::min(19.5f, DistanceMeters() * 0.015f);
    const float jetSpeedBoost = (m_jetpackTimer > 0.0f) ? 1.35f : 1.0f;
    m_playerZ -= m_speed * jetSpeedBoost * dt;

    // Power-up countdown timers
    if (m_rollTimer > 0.0f) m_rollTimer = std::max(0.0f, m_rollTimer - dt);
    if (m_magnetTimer > 0.0f) m_magnetTimer = std::max(0.0f, m_magnetTimer - dt);
    if (m_sneakerTimer > 0.0f) m_sneakerTimer = std::max(0.0f, m_sneakerTimer - dt);
    if (m_multTimer > 0.0f) m_multTimer = std::max(0.0f, m_multTimer - dt);
    if (m_boardTimer > 0.0f) m_boardTimer = std::max(0.0f, m_boardTimer - dt);
    if (m_invulnTimer > 0.0f) m_invulnTimer = std::max(0.0f, m_invulnTimer - dt);
    if (m_guardTimer > 0.0f) m_guardTimer = std::max(0.0f, m_guardTimer - dt);

    // Smooth lane X tracking + subtle roll banking
    const float targetX = static_cast<float>(m_targetLane) * kLaneSpacing;
    const float prevX = m_playerX;
    const float laneAlpha = 1.0f - std::exp(-dt * 18.0f);
    m_playerX += (targetX - m_playerX) * laneAlpha;
    const float targetBank = std::clamp((prevX - targetX) * 0.25f, -0.38f, 0.38f);
    m_bankAngle += (targetBank - m_bankAngle) * (1.0f - std::exp(-dt * 14.0f));

    // Move Express Trains forward (+Z toward player)
    for (auto& ob : m_obstacles) {
        if (ob.kind == ObstacleKind::MovingTrain && !ob.cleared) {
            ob.zCenter += 11.5f * dt;
            if (m_registry.Valid(ob.entity)) {
                m_registry.Get<forge::math::Transform>(ob.entity).position.z = ob.zCenter;
            }
        }
    }

    // Vertical physics (Jetpack hover vs Gravity + Ramp/Train floor elevation)
    if (m_jetpackTimer > 0.0f) {
        m_jetpackTimer = std::max(0.0f, m_jetpackTimer - dt);
        const float jetAlpha = 1.0f - std::exp(-dt * 6.0f);
        m_playerY += (6.6f - m_playerY) * jetAlpha;
        m_velY = 0.0f;
        m_grounded = false;

        // Spawn continuous sky coin stream along Jetpack path
        m_jetCoinAccum += m_speed * jetSpeedBoost * dt;
        if (m_jetCoinAccum >= 3.2f) {
            m_jetCoinAccum = 0.0f;
            const int chunkIdx = static_cast<int>(std::floor(-m_playerZ / kChunkLength));
            AddCoinLine(chunkIdx, m_targetLane, m_playerZ - 26.0f, 1, 1.0f, 6.6f);
        }

        if (m_jetpackTimer <= 0.0f) {
            m_invulnTimer = 1.2f; // safe landing grace after exiting flight
        }
    } else {
        const float floorY = EvaluateFloorY(m_playerX, m_playerZ, m_playerY);
        if (!m_grounded || m_playerY > floorY + 0.04f) {
            m_velY -= 31.0f * dt;
            m_playerY += m_velY * dt;
            const float newFloor = EvaluateFloorY(m_playerX, m_playerZ, m_playerY);
            if (m_playerY <= newFloor) {
                m_playerY = newFloor;
                m_velY = 0.0f;
                m_grounded = true;
            }
        } else {
            m_playerY = floorY;
            m_velY = 0.0f;
            m_grounded = true;
        }
        m_coyoteTimer = m_grounded ? 0.10f : std::max(0.0f, m_coyoteTimer - dt);
    }

    // Obstacle collision checks (skipped during Jetpack or invulnerability grace)
    if (!m_attractMode && m_jetpackTimer <= 0.0f && m_invulnTimer <= 0.0f) {
        const float footY = m_playerY;
        const float headY = m_playerY + (m_rollTimer > 0.0f ? 0.78f : 1.68f);

        for (auto& ob : m_obstacles) {
            if (ob.cleared || ob.kind == ObstacleKind::Ramp) {
                continue;
            }
            const float laneX = static_cast<float>(ob.lane) * kLaneSpacing;
            const float dx = std::abs(m_playerX - laneX);
            const float dz = std::abs(m_playerZ - ob.zCenter);
            if (dx >= 1.12f || dz >= (ob.zHalfLen + 0.25f)) {
                continue;
            }

            bool hit = false;
            if (ob.kind == ObstacleKind::LowBarrier) {
                hit = (footY < 0.88f);
            } else if (ob.kind == ObstacleKind::HighBarrier) {
                hit = (headY > 1.26f);
            } else {
                // Stationary or Moving Train: roof >= 2.85 is safe
                hit = (footY < 2.85f);
            }

            if (!hit) {
                continue;
            }

            // Determine head-on vs side-scrape stumble
            const bool sideScrape =
                (dx > 0.72f) && (ob.kind == ObstacleKind::StationaryTrain ||
                                 ob.kind == ObstacleKind::MovingTrain);
            if (sideScrape) {
                m_targetLane = m_prevSafeLane;
                m_invulnTimer = 0.45f;
                if (m_guardTimer > 0.35f) {
                    m_gameOver = true;
                    ev.crashed = true;
                    AddBanner("BUSTED!", {1.0f, 0.25f, 0.22f, 1.0f});
                } else {
                    m_guardTimer = 4.5f;
                    ev.stumbled = true;
                    AddBanner("CLOSE CALL!", {1.0f, 0.72f, 0.16f, 1.0f});
                }
                break;
            }

            if (m_boardTimer > 0.0f) {
                // Hoverboard absorbs crash and clears obstacle!
                m_boardTimer = 0.0f;
                m_invulnTimer = 1.6f;
                ob.cleared = true;
                if (m_registry.Valid(ob.entity)) {
                    m_registry.Destroy(ob.entity);
                    ob.entity = forge::ecs::kNullEntity;
                }
                ev.boardSaved = true;
                AddBanner("BOARD SHIELD SAVED!", {0.26f, 0.95f, 1.0f, 1.0f});
                SpawnBurst({m_playerX, m_playerY + 0.9f, m_playerZ},
                           {0.25f, 0.94f, 1.0f, 1.0f}, 36, 7.5f);
                break;
            }

            m_gameOver = true;
            ev.crashed = true;
            AddBanner("CRASHED!", {1.0f, 0.24f, 0.20f, 1.0f});
            SpawnBurst({m_playerX, m_playerY + 0.9f, m_playerZ},
                       {1.0f, 0.42f, 0.16f, 1.0f}, 36, 7.0f);
            break;
        }
    }

    // Score increments with speed and multiplier
    m_score += static_cast<double>(m_speed * jetSpeedBoost * dt * 2.5f *
                                   static_cast<float>(ScoreMultiplier()));

    // Coins & Power-Up Pickups (with Coin Magnet attraction)
    const forge::math::Vec3 playerCenter{m_playerX, m_playerY + 0.90f, m_playerZ};
    for (auto& pk : m_pickups) {
        if (pk.collected) {
            continue;
        }
        if (!pk.isPowerup && m_magnetTimer > 0.0f) {
            const float dist = glm::length(playerCenter - pk.pos);
            if (dist < 18.0f && dist > 0.05f) {
                const forge::math::Vec3 dir = (playerCenter - pk.pos) / dist;
                pk.pos += dir * (38.0f * dt);
            }
        }

        if (m_registry.Valid(pk.entity)) {
            auto& tr = m_registry.Get<forge::math::Transform>(pk.entity);
            tr.position = pk.pos;
            tr.rotation = glm::angleAxis(m_runTime * 3.5f + pk.pos.z * 0.3f,
                                         forge::math::Vec3(0.0f, 1.0f, 0.0f));
        }

        const float grabRadius = pk.isPowerup ? 1.25f : 1.15f;
        const forge::math::Vec3 diff = pk.pos - playerCenter;
        if (glm::dot(diff, diff) <= grabRadius * grabRadius) {
            pk.collected = true;
            if (m_registry.Valid(pk.entity)) {
                m_registry.Destroy(pk.entity);
                pk.entity = forge::ecs::kNullEntity;
            }
            if (pk.isPowerup) {
                const float dur = save.PowerupDuration(pk.pType);
                switch (pk.pType) {
                case PowerupType::Magnet:
                    m_magnetTimer = dur;
                    AddBanner("COIN MAGNET!", {1.0f, 0.35f, 0.35f, 1.0f});
                    break;
                case PowerupType::Jetpack:
                    m_jetpackTimer = dur;
                    AddBanner("JETPACK BOOST!", {1.0f, 0.65f, 0.14f, 1.0f});
                    break;
                case PowerupType::Sneakers:
                    m_sneakerTimer = dur;
                    AddBanner("SUPER SNEAKERS!", {0.32f, 0.96f, 0.45f, 1.0f});
                    break;
                case PowerupType::Multiplier:
                    m_multTimer = dur;
                    AddBanner("2X MULTIPLIER!", {0.30f, 0.90f, 1.0f, 1.0f});
                    break;
                }
                ev.powerupPicked = true;
                SpawnBurst(pk.pos, {0.32f, 0.94f, 1.0f, 1.0f}, 22, 5.2f);
            } else {
                m_runCoins += ScoreMultiplier();
                m_score += static_cast<double>(15 * ScoreMultiplier());
                ev.coinPicked = true;
                SpawnBurst(pk.pos, {1.0f, 0.88f, 0.18f, 1.0f}, 10, 3.8f);
            }
        }
    }

    // Update runner, hoverboard, guard, light & particle emitter transforms
    if (m_registry.Valid(m_runnerEntity)) {
        auto& rt = m_registry.Get<forge::math::Transform>(m_runnerEntity);
        rt.position = {m_playerX, m_playerY + (m_boardTimer > 0.0f ? 0.16f : 0.0f), m_playerZ};
        rt.rotation = glm::angleAxis(m_bankAngle, forge::math::Vec3(0.0f, 0.0f, 1.0f));
    }

    if (m_registry.Valid(m_boardEntity)) {
        auto& bt = m_registry.Get<forge::math::Transform>(m_boardEntity);
        if (m_boardTimer > 0.0f && m_jetpackTimer <= 0.0f) {
            bt.position = {m_playerX, m_playerY + 0.04f, m_playerZ};
            bt.rotation = glm::angleAxis(m_bankAngle * 1.4f, forge::math::Vec3(0.0f, 0.0f, 1.0f));
        } else {
            bt.position = {0.0f, -50.0f, 0.0f};
        }
    }

    if (m_registry.Valid(m_guardEntity)) {
        auto& gt = m_registry.Get<forge::math::Transform>(m_guardEntity);
        const float guardZ =
            m_attractMode ? (m_playerZ + 12.0f)
                          : (m_playerZ + ((m_guardTimer > 0.0f) ? 2.55f : 12.0f));
        const float guardX = m_attractMode ? 0.0f : (m_playerX * 0.72f - 0.55f);
        gt.position = {guardX, EvaluateFloorY(guardX, guardZ, 0.0f), guardZ};
    }

    if (m_registry.Valid(m_runnerLight)) {
        auto& lt = m_registry.Get<forge::math::Transform>(m_runnerLight);
        lt.position = {m_playerX, m_playerY + 1.8f, m_playerZ - 1.5f};
    }

    if (m_registry.Valid(m_trailEmitter)) {
        auto& tt = m_registry.Get<forge::math::Transform>(m_trailEmitter);
        auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_trailEmitter);
        if (m_jetpackTimer > 0.0f) {
            tt.position = {m_playerX, m_playerY + 0.65f, m_playerZ + 0.25f};
            em.ratePerSec = 90.0f;
            em.startSize = 0.28f;
            em.colorGradient = {{0.0f, {1.0f, 0.92f, 0.45f, 1.0f}},
                                {0.4f, {1.0f, 0.42f, 0.08f, 0.95f}},
                                {1.0f, {0.35f, 0.10f, 0.05f, 0.0f}}};
        } else if (m_boardTimer > 0.0f) {
            tt.position = {m_playerX, m_playerY + 0.14f, m_playerZ + 0.55f};
            em.ratePerSec = 55.0f;
            em.startSize = 0.20f;
            const auto& bc = GetCharacters()[static_cast<std::size_t>(m_charIdx)].boardColor;
            em.colorGradient = {{0.0f, bc},
                                {0.6f, bc * 0.8f},
                                {1.0f, {bc.r, bc.g, bc.b, 0.0f}}};
        } else {
            tt.position = {m_playerX, m_playerY + 0.10f, m_playerZ + 0.20f};
            em.ratePerSec = m_grounded ? 16.0f : 4.0f;
            em.startSize = 0.11f;
            em.colorGradient = {{0.0f, {0.65f, 0.62f, 0.56f, 0.60f}},
                                {1.0f, {0.40f, 0.38f, 0.36f, 0.0f}}};
        }
    }

    for (auto& b : m_banners) {
        b.age += dt;
    }
    while (!m_banners.empty() && m_banners.front().age >= m_banners.front().duration) {
        m_banners.pop_front();
    }

    UpdateBones(dt);
    forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);

    // Synchronized camera lock along -Z so runner stays crisp with zero fixed-step judder
    const float smoothCamXAlpha = 1.0f - std::exp(-dt * 9.0f);
    const float smoothCamYAlpha = 1.0f - std::exp(-dt * 8.0f);
    m_camX += (m_playerX * 0.72f - m_camX) * smoothCamXAlpha;
    m_camY += ((m_playerY + 3.45f) - m_camY) * smoothCamYAlpha;
    m_camDist = (m_jetpackTimer > 0.0f) ? 7.8f : 6.9f;

    EnsureChunksAhead();
    PruneOldChunks();

    return ev;
}

void DashWorld::UpdateBones(float dt) {
    m_stridePhase += dt * (m_speed * 0.72f);

    auto writeCharacterPose = [&](int baseIdx, float phase, bool jumping, bool rolling,
                                  bool jetpack, bool hoverboard) {
        forge::math::Mat4 root(1.0f);
        float legAmp = 0.92f;
        float armAmp = 0.85f;
        float bounceY = 0.06f * std::abs(std::sin(phase));

        if (jetpack) {
            root = glm::translate(forge::math::Mat4(1.0f), {0.0f, 0.35f, 0.0f}) *
                   PivotRotX({0.0f, 1.0f, 0.0f}, -0.88f);
            legAmp = 0.14f;
            armAmp = 0.18f;
            bounceY = 0.0f;
        } else if (rolling) {
            root = glm::scale(forge::math::Mat4(1.0f), {1.0f, 0.56f, 1.0f}) *
                   PivotRotX({0.0f, 0.5f, 0.0f}, -0.52f);
            legAmp = 0.35f;
            armAmp = 0.35f;
            bounceY = 0.0f;
        } else if (jumping) {
            root = glm::translate(forge::math::Mat4(1.0f), {0.0f, 0.06f, 0.0f});
            legAmp = 0.45f;
            armAmp = 0.65f;
            bounceY = 0.0f;
        } else if (hoverboard) {
            root = glm::rotate(forge::math::Mat4(1.0f), 0.52f, {0.0f, 1.0f, 0.0f});
            legAmp = 0.08f;
            armAmp = 0.18f;
            bounceY = 0.04f * std::sin(phase * 0.5f);
        } else {
            root = glm::translate(forge::math::Mat4(1.0f), {0.0f, bounceY, 0.0f}) *
                   PivotRotX({0.0f, 0.85f, 0.0f}, -0.14f);
        }

        const float s = std::sin(phase);
        const auto bi = static_cast<std::size_t>(baseIdx);
        m_bones[bi + 0] = root;
        m_bones[bi + 1] = root;
        m_bones[bi + 2] = root;
        m_bones[bi + 3] = root * PivotRotX({-0.32f, 1.42f, 0.0f}, -s * armAmp);
        m_bones[bi + 4] = root * PivotRotX({0.32f, 1.42f, 0.0f}, s * armAmp);
        m_bones[bi + 5] = root * PivotRotX({-0.12f, 0.80f, 0.0f}, s * legAmp);
        m_bones[bi + 6] = root * PivotRotX({0.12f, 0.80f, 0.0f}, -s * legAmp);
    };

    writeCharacterPose(0, m_stridePhase, !m_grounded, m_rollTimer > 0.0f, m_jetpackTimer > 0.0f,
                       m_boardTimer > 0.0f);
    writeCharacterPose(7, m_stridePhase + 0.9f, false, false, false, false);
}

forge::render::RenderCamera DashWorld::BuildCamera(float aspectRatio, bool menuPreview) const {
    forge::render::RenderCamera cam;
    if (menuPreview) {
        cam.position = {m_playerX + 1.6f, m_playerY + 2.3f, m_playerZ + 4.8f};
        const forge::math::Vec3 tgt{m_playerX - 0.6f, m_playerY + 1.25f, m_playerZ - 12.0f};
        cam.view = glm::lookAt(cam.position, tgt, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    } else {
        cam.position = {m_camX, m_camY, m_playerZ + m_camDist};
        const forge::math::Vec3 tgt{m_camX * 0.8f, m_playerY + 1.55f, m_playerZ - 14.0f};
        cam.view = glm::lookAt(cam.position, tgt, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    }
    cam.proj = forge::math::PerspectiveReversedZ(glm::radians(58.0f), std::max(0.2f, aspectRatio),
                                                 0.08f, 220.0f);
    cam.nearClip = 0.08f;
    cam.farClip = 220.0f;
    return cam;
}

forge::render::RenderSettings DashWorld::BuildRenderSettings(bool lowPowerMode) const {
    forge::render::RenderSettings s;
    s.exposure = 0.94f;
    s.bloomIntensity = lowPowerMode ? 0.0f : 0.16f;
    s.ssaoStrength = lowPowerMode ? 0.0f : 0.36f;
    s.fogDensity = 0.0055f;
    s.fogColor = {0.26f, 0.42f, 0.66f};
    s.enableShadows = true;
    s.enableSsao = !lowPowerMode;
    s.enableBloom = !lowPowerMode;
    s.enableMsaa = !lowPowerMode;
    s.enableFxaa = true;
    return s;
    return s;
}

float DashWorld::MagnetFraction(const DashSaveData& save) const {
    return std::clamp(m_magnetTimer / save.PowerupDuration(PowerupType::Magnet), 0.0f, 1.0f);
}

float DashWorld::JetpackFraction(const DashSaveData& save) const {
    return std::clamp(m_jetpackTimer / save.PowerupDuration(PowerupType::Jetpack), 0.0f, 1.0f);
}

float DashWorld::SneakersFraction(const DashSaveData& save) const {
    return std::clamp(m_sneakerTimer / save.PowerupDuration(PowerupType::Sneakers), 0.0f, 1.0f);
}

float DashWorld::MultiplierFraction(const DashSaveData& save) const {
    return std::clamp(m_multTimer / save.PowerupDuration(PowerupType::Multiplier), 0.0f, 1.0f);
}

float DashWorld::BoardFraction() const {
    return std::clamp(m_boardTimer / kBoardMaxSec, 0.0f, 1.0f);
}

void DashWorld::InjectTestObstacle(ObstacleKind kind, int lane, float zCenter) {
    AddObstacle(0, kind, std::clamp(lane, -1, 1), zCenter, 0);
}

void DashWorld::InjectTestCoin(int lane, float y, float zPos) {
    AddCoinLine(0, std::clamp(lane, -1, 1), zPos, 1, 1.0f, y);
}

void DashWorld::GrantPowerupForTest(PowerupType type, const DashSaveData& save) {
    const float d = save.PowerupDuration(type);
    switch (type) {
    case PowerupType::Magnet: m_magnetTimer = d; break;
    case PowerupType::Jetpack: m_jetpackTimer = d; break;
    case PowerupType::Sneakers: m_sneakerTimer = d; break;
    case PowerupType::Multiplier: m_multTimer = d; break;
    }
}

void DashWorld::SetHoverboardForTest(float seconds) {
    m_boardTimer = std::max(0.0f, seconds);
}

void DashWorld::EnsureChunksAhead() {
    const int aheadChunk = static_cast<int>(std::floor(-m_playerZ / kChunkLength)) + 4;
    while (m_nextChunkIdx <= aheadChunk) {
        SpawnChunk(m_nextChunkIdx++);
    }
}

void DashWorld::SpawnChunk(int chunkIdx) {
    const float zStart = -static_cast<float>(chunkIdx) * kChunkLength; // e.g., 0, -30, -60
    ChunkRecord rec;
    rec.index = chunkIdx;

    if (m_renderer != nullptr) {
        auto trEnt = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(trEnt, forge::math::Transform{{0.0f, 0.0f, zStart}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "dash:track";
        mr.materialPreset = "dash:track_mat";
        mr.roughness = 0.86f;
        mr.castShadow = false;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(trEnt, std::move(mr));
        rec.entities.push_back(trEnt);

        auto ganEnt = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(
            ganEnt, forge::math::Transform{{0.0f, 0.0f, zStart - 15.0f}});
        forge::assets::MeshRendererComponent gMr;
        gMr.meshPath = "dash:gantry";
        gMr.metallic = 0.65f;
        gMr.roughness = 0.35f;
        gMr.emissiveColor = {0.06f, 0.22f, 0.30f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(ganEnt, std::move(gMr));
        rec.entities.push_back(ganEnt);

        if ((chunkIdx % 2) == 0) {
            auto sigLight = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(
                sigLight, forge::math::Transform{{0.0f, 5.2f, zStart - 15.0f}});
            forge::assets::LightComponent sl;
            sl.type = forge::assets::LightType::Point;
            sl.color = {0.35f, 0.85f, 1.0f};
            sl.intensity = 7.5f;
            sl.range = 16.0f;
            m_registry.Emplace<forge::assets::LightComponent>(sigLight, sl);
            rec.entities.push_back(sigLight);
        }
    }

    if (chunkIdx == 0) {
        // Starter runway: center coin streak + gentle jump hurdle
        AddCoinLine(chunkIdx, 0, -9.0f, 5, 1.8f, 0.85f);
        AddObstacle(chunkIdx, ObstacleKind::LowBarrier, 0, -21.0f);
        AddCoinLine(chunkIdx, 0, -19.2f, 3, 1.8f, 2.0f, true);
    } else if (chunkIdx > 0) {
        const std::uint32_t r = NextRng(m_rng);
        const int openLane = static_cast<int>(r % 3U) - 1;
        const int altLane = (openLane == 1) ? -1 : openLane + 1;
        const int thirdLane = 0 - openLane - altLane;

        // Place stationary or ramp+train setup cleanly avoiding full 3-lane block
        if ((r & 4U) != 0U) {
            // Ramp onto train in altLane + roof coins!
            AddObstacle(chunkIdx, ObstacleKind::Ramp, altLane, zStart - 5.5f);
            AddObstacle(chunkIdx, ObstacleKind::StationaryTrain, altLane, zStart - 14.0f,
                        static_cast<int>((r >> 3U) % 3U));
            AddCoinLine(chunkIdx, altLane, zStart - 10.0f, 5, 2.0f, 4.10f);
        } else {
            AddObstacle(chunkIdx, ObstacleKind::LowBarrier, altLane, zStart - 11.0f);
            AddCoinLine(chunkIdx, altLane, zStart - 9.2f, 3, 1.8f, 2.05f, true);
        }

        // Open lane gets clear coin ribbon or jumpable/rollable challenge near end of chunk
        if ((r & 8U) != 0U) {
            AddObstacle(chunkIdx, ObstacleKind::HighBarrier, openLane, zStart - 22.0f);
            AddCoinLine(chunkIdx, openLane, zStart - 18.0f, 5, 1.8f, 0.72f);
        } else {
            AddCoinLine(chunkIdx, openLane, zStart - 6.0f, 6, 2.4f, 0.85f);
        }

        // Third lane gets moving express train or stationary car
        if ((r & 16U) != 0U) {
            AddObstacle(chunkIdx, ObstacleKind::MovingTrain, thirdLane, zStart - 24.0f,
                        static_cast<int>((r >> 5U) % 3U));
        } else {
            AddObstacle(chunkIdx, ObstacleKind::StationaryTrain, thirdLane, zStart - 18.0f,
                        static_cast<int>((r >> 5U) % 3U));
        }

        // Spawn a Power-Up every 2nd chunk
        if ((chunkIdx % 2) == 1) {
            const auto pt = static_cast<PowerupType>((chunkIdx / 2) % kNumPowerups);
            AddPowerupPickup(chunkIdx, pt, openLane, 1.05f, zStart - 15.0f);
        }
    }

    m_chunks.push_back(std::move(rec));
}

void DashWorld::PruneOldChunks() {
    const float pruneAfterZ = m_playerZ + 20.0f;
    while (!m_chunks.empty()) {
        // Chunk k covers [-(k+1)*L, -k*L]; prune only once its leading -Z edge passes behind camera.
        const float chunkFrontZ = -static_cast<float>(m_chunks.front().index + 1) * kChunkLength;
        if (chunkFrontZ <= pruneAfterZ) {
            break;
        }
        const int deadIdx = m_chunks.front().index;
        for (auto e : m_chunks.front().entities) {
            if (m_registry.Valid(e)) {
                m_registry.Destroy(e);
            }
        }
        for (auto& ob : m_obstacles) {
            if (ob.chunkIndex == deadIdx && m_registry.Valid(ob.entity)) {
                m_registry.Destroy(ob.entity);
                ob.entity = forge::ecs::kNullEntity;
            }
        }
        for (auto& pk : m_pickups) {
            if (pk.chunkIndex == deadIdx && m_registry.Valid(pk.entity)) {
                m_registry.Destroy(pk.entity);
                pk.entity = forge::ecs::kNullEntity;
            }
        }
        m_chunks.pop_front();
    }

    m_obstacles.erase(std::remove_if(m_obstacles.begin(), m_obstacles.end(),
                                     [pruneAfterZ](const ObstacleRec& o) {
                                         return o.zCenter - o.zHalfLen > pruneAfterZ;
                                     }),
                      m_obstacles.end());
    m_pickups.erase(std::remove_if(m_pickups.begin(), m_pickups.end(),
                                   [pruneAfterZ](const PickupRec& p) {
                                       return p.collected || p.pos.z > pruneAfterZ;
                                   }),
                    m_pickups.end());
}

void DashWorld::AddObstacle(int chunkIdx,
                            ObstacleKind kind,
                            int lane,
                            float zCenter,
                            int variant) {
    ObstacleRec rec;
    rec.chunkIndex = chunkIdx;
    rec.kind = kind;
    rec.lane = lane;
    rec.zCenter = zCenter;
    rec.zHalfLen = (kind == ObstacleKind::StationaryTrain || kind == ObstacleKind::MovingTrain)
                       ? 5.25f
                       : (kind == ObstacleKind::Ramp ? 3.25f : 0.25f);

    if (m_renderer != nullptr) {
        rec.entity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(
            rec.entity, forge::math::Transform{{static_cast<float>(lane) * kLaneSpacing, 0.0f, zCenter}});
        forge::assets::MeshRendererComponent mr;
        switch (kind) {
        case ObstacleKind::LowBarrier:
            mr.meshPath = "dash:barrier_low";
            mr.roughness = 0.45f;
            break;
        case ObstacleKind::HighBarrier:
            mr.meshPath = "dash:barrier_high";
            mr.roughness = 0.45f;
            break;
        case ObstacleKind::Ramp:
            mr.meshPath = "dash:ramp";
            mr.roughness = 0.40f;
            break;
        case ObstacleKind::StationaryTrain:
        case ObstacleKind::MovingTrain: {
            static const char* kTrainMeshes[3] = {"dash:train_red", "dash:train_blue",
                                                  "dash:train_teal"};
            mr.meshPath = kTrainMeshes[variant % 3];
            mr.metallic = 0.35f;
            mr.roughness = 0.32f;
            break;
        }
        }
        m_registry.Emplace<forge::assets::MeshRendererComponent>(rec.entity, std::move(mr));
    }

    m_obstacles.push_back(rec);
}

void DashWorld::AddCoinLine(int chunkIdx,
                            int lane,
                            float startZ,
                            int count,
                            float stepZ,
                            float baseY,
                            bool jumpArc) {
    const float lx = static_cast<float>(lane) * kLaneSpacing;
    for (int i = 0; i < count; ++i) {
        const float arc =
            jumpArc ? std::sin(3.14159f * static_cast<float>(i + 1) / static_cast<float>(count + 1)) * 0.7f
                    : 0.0f;
        const forge::math::Vec3 pos{lx, baseY + arc, startZ - static_cast<float>(i) * stepZ};
        forge::ecs::Entity e = forge::ecs::kNullEntity;
        if (m_renderer != nullptr) {
            e = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(e, forge::math::Transform{pos});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "dash:coin";
            mr.metallic = 0.90f;
            mr.roughness = 0.18f;
            mr.emissiveColor = {0.35f, 0.24f, 0.02f};
            m_registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
        }
        m_pickups.push_back({chunkIdx, false, PowerupType::Magnet, pos, false, e});
    }
}

void DashWorld::AddPowerupPickup(int chunkIdx,
                                 PowerupType type,
                                 int lane,
                                 float y,
                                 float zPos) {
    const forge::math::Vec3 pos{static_cast<float>(lane) * kLaneSpacing, y, zPos};
    forge::ecs::Entity e = forge::ecs::kNullEntity;
    if (m_renderer != nullptr) {
        e = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(e, forge::math::Transform{pos});
        forge::assets::MeshRendererComponent mr;
        switch (type) {
        case PowerupType::Magnet: mr.meshPath = "dash:pw_magnet"; break;
        case PowerupType::Jetpack: mr.meshPath = "dash:pw_jetpack"; break;
        case PowerupType::Sneakers: mr.meshPath = "dash:pw_sneakers"; break;
        case PowerupType::Multiplier: mr.meshPath = "dash:pw_mult"; break;
        }
        mr.metallic = 0.55f;
        mr.roughness = 0.22f;
        mr.emissiveColor = {0.22f, 0.30f, 0.38f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
    }
    m_pickups.push_back({chunkIdx, true, type, pos, false, e});
}

void DashWorld::AddBanner(const std::string& text, const forge::math::Vec4& col) {
    m_banners.push_back({text, col, 0.0f, 1.35f});
    while (m_banners.size() > 4) {
        m_banners.pop_front();
    }
}

void DashWorld::SpawnBurst(const forge::math::Vec3& pos,
                           const forge::math::Vec4& col,
                           int count,
                           float speed) {
    if (!m_registry.Valid(m_burstEmitter)) {
        return;
    }
    auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter);
    em.speedMin = speed * 0.45f;
    em.speedMax = speed;
    em.colorGradient = {{0.0f, col}, {0.5f, col}, {1.0f, {col.r, col.g, col.b, 0.0f}}};
    forge::gameplay::ParticleSystem::EmitBurst(em, pos, static_cast<std::uint32_t>(std::max(1, count)));
}

float DashWorld::EvaluateFloorY(float px, float pz, float curY) const {
    float bestFloor = 0.0f;
    for (const auto& ob : m_obstacles) {
        if (ob.cleared) continue;
        const float laneX = static_cast<float>(ob.lane) * kLaneSpacing;
        if (std::abs(px - laneX) > 1.15f) continue;
        if (std::abs(pz - ob.zCenter) > ob.zHalfLen) continue;

        if (ob.kind == ObstacleKind::StationaryTrain || ob.kind == ObstacleKind::MovingTrain) {
            if (curY >= 2.75f) {
                bestFloor = std::max(bestFloor, 3.25f);
            }
        } else if (ob.kind == ObstacleKind::Ramp) {
            const float zFront = ob.zCenter + 3.25f;
            const float t = std::clamp((zFront - pz) / 6.5f, 0.0f, 1.0f);
            bestFloor = std::max(bestFloor, t * 3.25f);
        }
    }
    return bestFloor;
}

} // namespace metro_dash
