#include "peak_climber/GameWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace peak_climber {

namespace {

constexpr float kTwoPi = 6.28318530718f;

float WrapAngleDelta(float cur, float prev) {
    float d = cur - prev;
    while (d > 3.14159265359f) d -= kTwoPi;
    while (d < -3.14159265359f) d += kTwoPi;
    return d;
}

} // namespace

void GameWorld::AttachRenderer(forge::render::Renderer* renderer) {
    m_renderer = renderer;
    if (m_renderer != nullptr) {
        m_renderer->UploadMesh("peak:coin", BuildCoinMesh(0.42f));
        m_renderer->UploadMesh("peak:fuel", BuildFuelCanMesh());
        m_renderer->UploadMesh("peak:cube", forge::assets::CreateCubeMesh(0.5f));
        m_renderer->UploadMesh("peak:cylinder", forge::assets::CreateCylinderMesh(0.10f, 1.0f, 12));
    }
}

void GameWorld::StartRun(const GameSaveData& save,
                         int stageIdx,
                         int vehicleIdx,
                         bool attractMode) {
    Shutdown();

    m_stageIdx = std::clamp(stageIdx, 0, kNumStages - 1);
    m_vehicleIdx = std::clamp(vehicleIdx, 0, kNumVehicles - 1);
    m_attractMode = attractMode;

    m_engineLevel = save.UpgradeLevel(m_vehicleIdx, UpgradeCategory::Engine);
    m_suspLevel = save.UpgradeLevel(m_vehicleIdx, UpgradeCategory::Suspension);
    m_tireLevel = save.UpgradeLevel(m_vehicleIdx, UpgradeCategory::Tires);
    m_fuelLevel = save.UpgradeLevel(m_vehicleIdx, UpgradeCategory::FuelTank);

    const auto& stage = GetStages()[static_cast<std::size_t>(m_stageIdx)];
    const auto& veh = GetVehicles()[static_cast<std::size_t>(m_vehicleIdx)];

    m_physics.Init({0.0f, stage.gravity});

    m_runTime = 0.0f;
    m_distanceMeters = 0.0f;
    m_nextMilestoneMeters = 100;
    m_speedKmh = 0.0f;
    m_normalizedRpm = 0.16f;
    m_maxFuel = veh.baseFuelSeconds * (1.0f + 0.16f * static_cast<float>(m_fuelLevel - 1));
    m_fuel = m_maxFuel;
    m_lowFuelTimer = 0.0f;
    m_airTime = 0.0f;
    m_airSpinAccum = 0.0f;
    m_prevChassisAngle = 0.0f;
    m_wasAirborne = false;
    m_wheelieTime = 0.0f;
    m_dustSpawnAccum = 0.0f;
    m_runCoins = 0;
    m_runTrickBonus = 0;
    m_runMilestoneBonus = 0;
    m_gameOverReason = GameOverReason::None;
    m_popups.clear();

    if (m_renderer != nullptr) {
        const std::string matKey = "peak_terrain_mat_" + std::to_string(m_stageIdx);
        if (m_renderer->GetOrCreateMaterial(matKey) == nullptr) {
            m_renderer->UploadMaterial(matKey, CreateStageTerrainMaterial(stage));
        }
        m_renderer->UploadMesh("peak:decor_" + std::to_string(m_stageIdx),
                               BuildStageDecorMesh(m_stageIdx));
        m_renderer->UploadMesh("peak:chassis", BuildVehicleChassisMesh(veh));
        m_renderer->UploadMesh("peak:wheel",
                               BuildWheelMesh(veh.wheelRadius, 0.34f, veh.accentColor));
        m_renderer->UploadMesh("peak:driver", BuildDriverMesh(veh.accentColor));
    }

    // Directional Sun Light angled for rich 3D shadow contrast across hills & fenders
    m_sunEntity = m_registry.Create();
    {
        forge::math::Transform lt;
        lt.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.34f, -0.64f, -0.69f)),
                                      forge::math::Vec3(0.0f, 1.0f, 0.0f));
        m_registry.Emplace<forge::math::Transform>(m_sunEntity, lt);
        forge::assets::LightComponent lc;
        lc.type = forge::assets::LightType::Directional;
        lc.color = m_stageIdx == 3 ? forge::math::Vec3(0.86f, 0.90f, 1.0f)
                                   : forge::math::Vec3(1.0f, 0.94f, 0.84f);
        lc.intensity = stage.sunIntensity;
        lc.castShadow = true;
        m_registry.Emplace<forge::assets::LightComponent>(m_sunEntity, lc);
    }

    // Dynamic Forward+ Car Headlight casting warm beam onto oncoming slopes & coins
    m_headlightEntity = m_registry.Create();
    {
        m_registry.Emplace<forge::math::Transform>(m_headlightEntity);
        forge::assets::LightComponent hl;
        hl.type = forge::assets::LightType::Point;
        hl.color = {1.0f, 0.88f, 0.62f};
        hl.intensity = 9.0f;
        hl.range = 12.0f;
        hl.castShadow = false;
        m_registry.Emplace<forge::assets::LightComponent>(m_headlightEntity, hl);
    }

    // Spawn terrain chunks before vehicle so wheels settle onto surface immediately
    EnsureChunksAround(0.0f);

    const float spawnX = 2.0f;
    const float groundY = EvaluateStageHeight(m_stageIdx, spawnX);
    const float chassisY = groundY + veh.wheelRadius + std::abs(veh.wheelAnchorY) + 0.15f;

    // 1. Chassis
    m_chassisEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(
        m_chassisEntity, forge::math::Transform{{spawnX, chassisY, 0.0f}});
    m_registry.Emplace<forge::physics::RigidBody2DComponent>(
        m_chassisEntity,
        forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic, 0.04f, 0.90f});
    m_registry.Emplace<forge::physics::BoxCollider2DComponent>(
        m_chassisEntity,
        forge::physics::BoxCollider2DComponent{{veh.chassisHalfW, veh.chassisHalfH},
                                               {0.0f, 0.0f},
                                               veh.chassisDensity,
                                               0.4f,
                                               0.05f});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "peak:chassis";
        mr.metallic = 0.55f;
        mr.roughness = 0.32f;
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_chassisEntity, std::move(mr));
    }

    // 2. Driver Helmet / Rollover Sensor Body welded above chassis
    const forge::math::Vec2 headLocal{-veh.chassisHalfW * 0.14f, veh.chassisHalfH + 0.50f};
    m_headEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(
        m_headEntity,
        forge::math::Transform{{spawnX + headLocal.x, chassisY + headLocal.y, 0.0f}});
    m_registry.Emplace<forge::physics::RigidBody2DComponent>(
        m_headEntity, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic});
    m_registry.Emplace<forge::physics::CircleCollider2DComponent>(
        m_headEntity, forge::physics::CircleCollider2DComponent{0.24f, {0.0f, 0.0f}, 0.15f, 0.6f, 0.05f});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "peak:driver";
        mr.metallic = 0.20f;
        mr.roughness = 0.38f;
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_headEntity, std::move(mr));
    }

    const float wheelFriction = stage.terrainFriction + 0.12f * static_cast<float>(m_tireLevel - 1);

    // 3. Rear & Front Wheels
    m_wheelLEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(
        m_wheelLEntity,
        forge::math::Transform{{spawnX - veh.wheelbaseHalf, chassisY + veh.wheelAnchorY, 0.0f}});
    m_registry.Emplace<forge::physics::RigidBody2DComponent>(
        m_wheelLEntity,
        forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic, 0.02f, 0.12f});
    m_registry.Emplace<forge::physics::CircleCollider2DComponent>(
        m_wheelLEntity,
        forge::physics::CircleCollider2DComponent{veh.wheelRadius,
                                                  {0.0f, 0.0f},
                                                  veh.wheelDensity,
                                                  wheelFriction,
                                                  0.05f});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "peak:wheel";
        mr.metallic = 0.35f;
        mr.roughness = 0.65f;
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_wheelLEntity, std::move(mr));
    }

    m_wheelREntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(
        m_wheelREntity,
        forge::math::Transform{{spawnX + veh.wheelbaseHalf, chassisY + veh.wheelAnchorY, 0.0f}});
    m_registry.Emplace<forge::physics::RigidBody2DComponent>(
        m_wheelREntity,
        forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic, 0.02f, 0.12f});
    m_registry.Emplace<forge::physics::CircleCollider2DComponent>(
        m_wheelREntity,
        forge::physics::CircleCollider2DComponent{veh.wheelRadius,
                                                  {0.0f, 0.0f},
                                                  veh.wheelDensity,
                                                  wheelFriction,
                                                  0.05f});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "peak:wheel";
        mr.metallic = 0.35f;
        mr.roughness = 0.65f;
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_wheelREntity, std::move(mr));
    }

    // Visual Suspension Struts connecting chassis well to axles
    auto makeStrut = [&]() -> forge::ecs::Entity {
        auto e = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(e);
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "peak:cylinder";
        mr.metallic = 0.85f;
        mr.roughness = 0.25f;
        mr.baseColor = {0.92f, 0.72f, 0.18f, 1.0f};
        mr.castShadow = false;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
        return e;
    };
    m_strutLEntity = makeStrut();
    m_strutREntity = makeStrut();

    // Immediately create Box2D bodies & connect Wheel/Weld joints
    m_physics.EnsureBodyCreated(m_registry, m_chassisEntity);
    m_physics.EnsureBodyCreated(m_registry, m_headEntity);
    m_physics.EnsureBodyCreated(m_registry, m_wheelLEntity);
    m_physics.EnsureBodyCreated(m_registry, m_wheelREntity);

    const auto& cRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_chassisEntity);
    const auto& hRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_headEntity);
    const auto& wLRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_wheelLEntity);
    const auto& wRRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_wheelREntity);

    m_headWeldJoint = m_physics.CreateWeldJoint(cRb, hRb, headLocal);

    const float hertz = veh.suspensionHertz * (1.0f + 0.08f * static_cast<float>(m_suspLevel - 1));
    const float damp =
        std::clamp(veh.suspensionDamping + 0.05f * static_cast<float>(m_suspLevel - 1), 0.2f, 0.92f);

    forge::physics::WheelJointDesc wd;
    wd.localAxis = {0.0f, 1.0f};
    wd.hertz = hertz;
    wd.dampingRatio = damp;
    wd.lowerTranslation = -0.30f;
    wd.upperTranslation = 0.24f;
    wd.enableMotor = true;
    wd.motorSpeed = 0.0f;
    wd.maxMotorTorque = 2.0f;

    wd.localAnchorOnChassis = {-veh.wheelbaseHalf, veh.wheelAnchorY};
    m_wheelJointL = m_physics.CreateWheelJoint(cRb, wLRb, wd);

    wd.localAnchorOnChassis = {veh.wheelbaseHalf, veh.wheelAnchorY};
    m_wheelJointR = m_physics.CreateWheelJoint(cRb, wRRb, wd);

    // Exhaust particle emitter
    m_exhaustEmitterEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(
        m_exhaustEmitterEntity,
        forge::math::Transform{{spawnX - veh.chassisHalfW, chassisY + 0.1f, 0.2f}});
    {
        forge::gameplay::ParticleEmitterComponent emitter;
        forge::gameplay::ParticleSystem::ApplyPreset(emitter, forge::gameplay::ParticlePreset::Smoke);
        emitter.ratePerSec = 24.0f;
        emitter.loop = true;
        emitter.emitting = true;
        emitter.lifetimeMin = 0.28f;
        emitter.lifetimeMax = 0.55f;
        emitter.startSize = 0.16f;
        emitter.gravity = {-0.8f, 1.6f, 0.0f};
        emitter.speedMin = 0.7f;
        emitter.speedMax = 1.8f;
        emitter.colorGradient = {{0.0f, {0.28f, 0.30f, 0.34f, 0.75f}},
                                 {0.6f, {0.42f, 0.44f, 0.48f, 0.35f}},
                                 {1.0f, {0.50f, 0.52f, 0.55f, 0.0f}}};
        m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_exhaustEmitterEntity,
                                                                      std::move(emitter));
    }

    // Shared burst particle emitter for coin/fuel/dust/flip/crash bursts
    m_burstEmitterEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_burstEmitterEntity);
    {
        forge::gameplay::ParticleEmitterComponent burst;
        forge::gameplay::ParticleSystem::ApplyPreset(burst, forge::gameplay::ParticlePreset::Sparks);
        burst.emitting = false;
        burst.ratePerSec = 0.0f;
        burst.burstCount = 0;
        burst.lifetimeMin = 0.22f;
        burst.lifetimeMax = 0.48f;
        burst.startSize = 0.14f;
        m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_burstEmitterEntity,
                                                                      std::move(burst));
    }

    m_camLeadSmooth = 2.2f;
    m_camX = spawnX + m_camLeadSmooth;
    m_camY = chassisY + 1.05f;
    m_camDist = 9.8f;
    m_currPose = CaptureVehiclePose();
    m_prevPose = m_currPose;
}

GameWorld::VehiclePoseSnapshot GameWorld::CaptureVehiclePose() const {
    VehiclePoseSnapshot snap;
    if (!m_registry.Valid(m_chassisEntity) || !m_registry.Valid(m_headEntity) ||
        !m_registry.Valid(m_wheelLEntity) || !m_registry.Valid(m_wheelREntity)) {
        return snap;
    }
    const auto& cT = m_registry.Get<forge::math::Transform>(m_chassisEntity);
    const auto& hT = m_registry.Get<forge::math::Transform>(m_headEntity);
    const auto& lT = m_registry.Get<forge::math::Transform>(m_wheelLEntity);
    const auto& rT = m_registry.Get<forge::math::Transform>(m_wheelREntity);
    snap.chassis = {cT.position, cT.rotation};
    snap.head = {hT.position, hT.rotation};
    snap.wheelL = {lT.position, lT.rotation};
    snap.wheelR = {rT.position, rT.rotation};
    snap.valid = true;
    return snap;
}

void GameWorld::Shutdown() {
    m_physics.DestroyJoint(m_wheelJointL);
    m_physics.DestroyJoint(m_wheelJointR);
    m_physics.DestroyJoint(m_headWeldJoint);
    m_wheelJointL = 0;
    m_wheelJointR = 0;
    m_headWeldJoint = 0;

    for (auto& ch : m_chunks) {
        m_physics.DestroyTerrainChain(ch.physicsChain);
    }
    m_chunks.clear();
    m_pickups.clear();
    m_physics.Shutdown();
    m_registry = forge::ecs::Registry{};
    m_chassisEntity = forge::ecs::kNullEntity;
    m_headEntity = forge::ecs::kNullEntity;
    m_wheelLEntity = forge::ecs::kNullEntity;
    m_wheelREntity = forge::ecs::kNullEntity;
    m_exhaustEmitterEntity = forge::ecs::kNullEntity;
    m_burstEmitterEntity = forge::ecs::kNullEntity;
    m_headlightEntity = forge::ecs::kNullEntity;
}

FrameEvents GameWorld::StepFixed(float dt, bool gas, bool brake) {
    FrameEvents ev;
    if (!m_registry.Valid(m_chassisEntity)) {
        return ev;
    }

    // Snapshot authoritative physics transforms before stepping so UpdateVisuals can interpolate
    if (m_currPose.valid) {
        m_prevPose = m_currPose;
    } else {
        m_prevPose = CaptureVehiclePose();
    }

    if (m_attractMode) {
        gas = true;
        brake = false;
        if (m_fuel < m_maxFuel * 0.4f) {
            m_fuel = m_maxFuel;
        }
    }

    if (IsGameOver()) {
        // Still allow gentle physics settling without engine input after crash
        m_physics.SetWheelJointMotor(m_wheelJointL, 0.0f, 1.5f);
        m_physics.SetWheelJointMotor(m_wheelJointR, 0.0f, 1.5f);
        m_physics.Step(dt, m_registry);
        return ev;
    }

    m_runTime += dt;
    const auto& veh = GetVehicles()[static_cast<std::size_t>(m_vehicleIdx)];
    const auto& cRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_chassisEntity);
    const auto& hRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_headEntity);
    const auto& wLRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_wheelLEntity);
    const auto& wRRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_wheelREntity);

    const float engineTorqueMul = 1.0f + 0.14f * static_cast<float>(m_engineLevel - 1);
    const float engineSpeedMul = 1.0f + 0.10f * static_cast<float>(m_engineLevel - 1);
    const float maxTorque = veh.baseTorque * engineTorqueMul;
    const float maxOmega = veh.baseMaxWheelOmega * engineSpeedMul;

    const bool hasFuel = m_fuel > 0.0f;
    float targetOmegaL = 0.0f;
    float torqueL = 1.5f;
    float targetOmegaR = 0.0f;
    float torqueR = 1.5f;

    if (hasFuel && gas && !brake) {
        // Negative omega spins clockwise (+Z axis) -> bottom moves left -> vehicle climbs +X!
        const float driveOmega = -maxOmega;
        if (veh.driveMode == DriveMode::RWD || veh.driveMode == DriveMode::AWD) {
            targetOmegaL = driveOmega;
            torqueL = maxTorque;
        }
        if (veh.driveMode == DriveMode::FWD || veh.driveMode == DriveMode::AWD) {
            targetOmegaR = driveOmega;
            torqueR = maxTorque;
        }
    } else if (hasFuel && brake && !gas) {
        // Brake & Reverse (+omega) applies to both wheels so stopping on hills feels strong
        targetOmegaL = maxOmega * 0.55f;
        targetOmegaR = maxOmega * 0.55f;
        torqueL = maxTorque * 0.90f;
        torqueR = maxTorque * 0.90f;
    }

    m_physics.SetWheelJointMotor(m_wheelJointL, targetOmegaL, torqueL);
    m_physics.SetWheelJointMotor(m_wheelJointR, targetOmegaR, torqueR);

    // Mid-air pitch control (Gas noses UP = +torque CCW, Brake noses DOWN = -torque CW)
    // Only apply manual pitch torque while airborne so flat-ground starts accelerate smoothly.
    const bool groundedL = m_physics.HasAnyContact(wLRb);
    const bool groundedR = m_physics.HasAnyContact(wRRb);
    const bool airborne = !groundedL && !groundedR;

    if (hasFuel && airborne) {
        if (gas && !brake) {
            m_physics.ApplyTorque(cRb, veh.airPitchTorque);
        } else if (brake && !gas) {
            m_physics.ApplyTorque(cRb, -veh.airPitchTorque);
        }
    }

    // Gentle speed-dependent air drag so extreme moon jumps feel crisp
    const forge::math::Vec2 velBefore = m_physics.GetLinearVelocity(cRb);
    if (std::abs(velBefore.x) > 4.0f) {
        m_physics.ApplyForce(cRb, {-0.18f * velBefore.x, 0.0f});
    }

    m_physics.Step(dt, m_registry);

    // Update position & metrics
    const auto& chassisTr = m_registry.Get<forge::math::Transform>(m_chassisEntity);
    const forge::math::Vec2 velAfter = m_physics.GetLinearVelocity(cRb);
    m_speedKmh = std::sqrt(velAfter.x * velAfter.x + velAfter.y * velAfter.y) * 3.6f;

    const float rpmTarget =
        (hasFuel && (gas || brake))
            ? std::clamp(0.32f + std::abs(m_speedKmh) / 85.0f + (gas ? 0.35f : 0.20f), 0.18f, 1.0f)
            : std::clamp(0.14f + std::abs(m_speedKmh) / 140.0f, 0.14f, 0.55f);
    m_normalizedRpm += (rpmTarget - m_normalizedRpm) * std::min(1.0f, dt * 8.0f);

    if (chassisTr.position.x > m_distanceMeters) {
        m_distanceMeters = chassisTr.position.x;
    }

    // Distance milestones
    if (static_cast<int>(m_distanceMeters) >= m_nextMilestoneMeters) {
        const int bonus = 150 + (m_nextMilestoneMeters / 100) * 50;
        m_runMilestoneBonus += bonus;
        AddPopup(std::to_string(m_nextMilestoneMeters) + "M REACHED! +" + std::to_string(bonus),
                 {0.30f, 0.92f, 1.0f, 1.0f});
        m_nextMilestoneMeters += 100;
        ev.milestoneReached = true;
    }

    // Fuel consumption
    if (!m_attractMode) {
        const float fuelBurn = (0.34f + (gas ? 0.66f : 0.0f) + (brake ? 0.24f : 0.0f)) * dt;
        m_fuel = std::max(0.0f, m_fuel - fuelBurn);
        if (m_fuel <= 0.0f && m_speedKmh < 1.8f) {
            m_lowFuelTimer += dt;
            if (m_lowFuelTimer >= 1.15f) {
                m_gameOverReason = GameOverReason::OutOfFuel;
                ev.outOfFuel = true;
            }
        } else {
            m_lowFuelTimer = 0.0f;
        }
    }

    // Trick detection (Airtime, Flips, Wheelie)
    const float curAngle = m_physics.GetAngle(cRb);
    if (airborne) {
        if (!m_wasAirborne) {
            m_airSpinAccum = 0.0f;
        } else {
            m_airSpinAccum += WrapAngleDelta(curAngle, m_prevChassisAngle);
            if (m_airSpinAccum >= 5.65f) { // ~324 deg threshold for satisfying responsive flip trigger
                m_airSpinAccum -= kTwoPi;
                m_runTrickBonus += 500;
                AddPopup("BACKFLIP! +500", {1.0f, 0.85f, 0.16f, 1.0f});
                SpawnBurstParticles({chassisTr.position.x, chassisTr.position.y + 0.8f, 0.2f},
                                    {1.0f, 0.88f, 0.2f, 1.0f}, 24, 5.5f);
                ev.trickAwarded = true;
            } else if (m_airSpinAccum <= -5.65f) {
                m_airSpinAccum += kTwoPi;
                m_runTrickBonus += 500;
                AddPopup("FRONTFLIP! +500", {1.0f, 0.65f, 0.16f, 1.0f});
                SpawnBurstParticles({chassisTr.position.x, chassisTr.position.y + 0.8f, 0.2f},
                                    {1.0f, 0.68f, 0.2f, 1.0f}, 24, 5.5f);
                ev.trickAwarded = true;
            }
        }
        m_airTime += dt;
    } else {
        if (m_wasAirborne && m_airTime >= 0.72f) {
            const int airPts = 40 + static_cast<int>(m_airTime * 55.0f);
            m_runTrickBonus += airPts;
            AddPopup("AIR TIME! +" + std::to_string(airPts), {0.55f, 0.96f, 0.45f, 1.0f});
            ev.trickAwarded = true;
        }
        if (m_wasAirborne && velBefore.y < -3.8f) {
            SpawnBurstParticles({chassisTr.position.x, chassisTr.position.y - 0.5f, 0.1f},
                                GetStages()[static_cast<std::size_t>(m_stageIdx)].soilColor, 16, 4.2f);
            ev.landedHard = true;
        }
        m_airTime = 0.0f;
        m_airSpinAccum = 0.0f;

        if (groundedL && !groundedR && curAngle > 0.28f && velAfter.x > 1.5f) {
            m_wheelieTime += dt;
            if (m_wheelieTime >= 1.15f) {
                m_wheelieTime = 0.0f;
                m_runTrickBonus += 100;
                AddPopup("WHEELIE! +100", {0.42f, 0.86f, 1.0f, 1.0f});
                ev.trickAwarded = true;
            }
        } else {
            m_wheelieTime = 0.0f;
        }
    }
    m_wasAirborne = airborne;
    m_prevChassisAngle = curAngle;

    // Driver helmet / neck rollover check
    if (!m_attractMode && m_runTime > 0.65f) {
        const forge::math::Vec3 upDir = chassisTr.rotation * forge::math::Vec3(0.0f, 1.0f, 0.0f);
        if (upDir.y < 0.35f && m_physics.HasAnyContact(hRb)) {
            m_gameOverReason = GameOverReason::NeckFlip;
            ev.crashed = true;
            SpawnBurstParticles({chassisTr.position.x, chassisTr.position.y + 0.6f, 0.2f},
                                {1.0f, 0.42f, 0.16f, 1.0f}, 36, 7.0f);
            AddPopup("NECK FLIP!", {1.0f, 0.24f, 0.22f, 1.0f});
        }
    }

    // Coin & Fuel Canister Pickups
    const forge::math::Vec2 carCenter(chassisTr.position.x, chassisTr.position.y);
    const float pickupRadiusSq = (veh.chassisHalfW + 0.85f) * (veh.chassisHalfW + 0.85f);
    for (auto& pk : m_pickups) {
        if (pk.collected) {
            continue;
        }
        const float dx = pk.x - carCenter.x;
        const float dy = pk.y - carCenter.y;
        if (dx * dx + dy * dy <= pickupRadiusSq) {
            pk.collected = true;
            if (m_registry.Valid(pk.entity)) {
                m_registry.Destroy(pk.entity);
                pk.entity = forge::ecs::kNullEntity;
            }
            if (pk.isFuel) {
                m_fuel = m_maxFuel;
                m_lowFuelTimer = 0.0f;
                AddPopup("FUEL FULL!", {0.32f, 0.96f, 0.48f, 1.0f});
                SpawnBurstParticles({pk.x, pk.y, 0.2f}, {1.0f, 0.30f, 0.22f, 1.0f}, 20, 4.8f);
                ev.fuelPicked = true;
            } else {
                m_runCoins += pk.coinValue;
                if (pk.coinValue >= 25) {
                    AddPopup("+" + std::to_string(pk.coinValue) + " COINS", {1.0f, 0.90f, 0.22f, 1.0f});
                }
                SpawnBurstParticles({pk.x, pk.y, 0.2f}, {1.0f, 0.88f, 0.18f, 1.0f}, 14, 4.0f);
                ev.coinPicked = true;
            }
        }
    }

    // Tire dirt kick-up particles when driving
    if ((groundedL || groundedR) && std::abs(velAfter.x) > 2.0f) {
        m_dustSpawnAccum += dt * std::min(30.0f, std::abs(velAfter.x) * 2.2f);
        if (m_dustSpawnAccum >= 1.0f) {
            const int n = static_cast<int>(m_dustSpawnAccum);
            m_dustSpawnAccum -= static_cast<float>(n);
            const auto& wTr = m_registry.Get<forge::math::Transform>(
                groundedL ? m_wheelLEntity : m_wheelREntity);
            SpawnBurstParticles({wTr.position.x - 0.25f, wTr.position.y - veh.wheelRadius * 0.7f, 0.1f},
                                GetStages()[static_cast<std::size_t>(m_stageIdx)].surfaceColor, n, 2.2f);
        }
    }

    // Stream chunks & cleanup far behind camera
    EnsureChunksAround(carCenter.x);
    PruneChunksBefore(carCenter.x - 85.0f);

    m_currPose = CaptureVehiclePose();
    return ev;
}

void GameWorld::UpdateVisuals(float dt,
                              forge::core::JobSystem& jobs,
                              CameraFraming framing,
                              float physicsAlpha) {
    if (!m_registry.Valid(m_chassisEntity)) {
        return;
    }

    const float alpha = std::clamp(physicsAlpha, 0.0f, 1.0f);
    if (m_prevPose.valid && m_currPose.valid) {
        auto applyBlend = [alpha](forge::math::Transform& tr, const BodyPose& a, const BodyPose& b) {
            tr.position = glm::mix(a.pos, b.pos, alpha);
            tr.rotation = glm::slerp(a.rot, b.rot, alpha);
        };
        applyBlend(m_registry.Get<forge::math::Transform>(m_chassisEntity), m_prevPose.chassis,
                   m_currPose.chassis);
        applyBlend(m_registry.Get<forge::math::Transform>(m_headEntity), m_prevPose.head,
                   m_currPose.head);
        applyBlend(m_registry.Get<forge::math::Transform>(m_wheelLEntity), m_prevPose.wheelL,
                   m_currPose.wheelL);
        applyBlend(m_registry.Get<forge::math::Transform>(m_wheelREntity), m_prevPose.wheelR,
                   m_currPose.wheelR);
    }

    const auto& veh = GetVehicles()[static_cast<std::size_t>(m_vehicleIdx)];
    const auto& cTr = m_registry.Get<forge::math::Transform>(m_chassisEntity);
    const auto& wLTr = m_registry.Get<forge::math::Transform>(m_wheelLEntity);
    const auto& wRTr = m_registry.Get<forge::math::Transform>(m_wheelREntity);
    const auto& cRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_chassisEntity);
    const forge::math::Vec2 vel = m_physics.GetLinearVelocity(cRb);

    // Align visual suspension struts between chassis mount point and axle
    auto updateStrut = [&](forge::ecs::Entity strutEnt, float localAnchorX,
                           const forge::math::Vec3& wheelPos) {
        if (!m_registry.Valid(strutEnt)) return;
        const forge::math::Vec3 mountWorld =
            cTr.position + (cTr.rotation * forge::math::Vec3(localAnchorX, 0.0f, 0.30f));
        const forge::math::Vec3 axleWorld{wheelPos.x, wheelPos.y, 0.26f};
        const forge::math::Vec3 diff = axleWorld - mountWorld;
        const float len = std::max(0.15f, glm::length(diff));
        auto& st = m_registry.Get<forge::math::Transform>(strutEnt);
        st.position = 0.5f * (mountWorld + axleWorld);
        st.scale = {0.75f, len, 0.75f};
        const float angleZ = std::atan2(diff.y, diff.x) - 1.5707963f;
        st.rotation = glm::angleAxis(angleZ, forge::math::Vec3(0.0f, 0.0f, 1.0f));
    };
    updateStrut(m_strutLEntity, -veh.wheelbaseHalf, wLTr.position);
    updateStrut(m_strutREntity, veh.wheelbaseHalf, wRTr.position);

    // Exhaust emitter tracks rear pipe; dynamic headlight illuminates slope ahead
    if (m_registry.Valid(m_exhaustEmitterEntity)) {
        auto& exTr = m_registry.Get<forge::math::Transform>(m_exhaustEmitterEntity);
        exTr.position =
            cTr.position + (cTr.rotation * forge::math::Vec3(-veh.chassisHalfW * 1.05f, 0.14f, 0.22f));
        auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_exhaustEmitterEntity);
        em.ratePerSec = IsGameOver() ? 4.0f : (14.0f + m_normalizedRpm * 42.0f);
    }
    if (m_registry.Valid(m_headlightEntity)) {
        auto& hlTr = m_registry.Get<forge::math::Transform>(m_headlightEntity);
        hlTr.position =
            cTr.position + (cTr.rotation * forge::math::Vec3(veh.chassisHalfW + 1.6f, 0.25f, 1.15f));
    }

    // Rotate coins & bob fuel canisters
    for (auto& pk : m_pickups) {
        if (pk.collected || !m_registry.Valid(pk.entity)) {
            continue;
        }
        auto& tr = m_registry.Get<forge::math::Transform>(pk.entity);
        if (pk.isFuel) {
            tr.position.y = pk.y + 0.10f * std::sin(m_runTime * 3.4f + pk.x * 0.2f);
            tr.rotation = glm::angleAxis(0.18f * std::sin(m_runTime * 2.2f),
                                         forge::math::Vec3(0.0f, 1.0f, 0.0f));
        } else {
            tr.rotation = glm::angleAxis(m_runTime * 3.2f + pk.x * 0.4f,
                                         forge::math::Vec3(0.0f, 1.0f, 0.0f));
        }
    }

    // Update floating trick popups
    for (auto& p : m_popups) {
        p.age += dt;
    }
    while (!m_popups.empty() && m_popups.front().age >= m_popups.front().lifetime) {
        m_popups.pop_front();
    }

    // Synchronized camera tracking: lock horizontally to interpolated chassis X + smooth lead offset
    // so the vehicle stays razor-sharp in motion without discrete fixed-step judder!
    const float groundAhead = EvaluateStageHeight(m_stageIdx, cTr.position.x + 2.0f);
    const float airBoost = std::max(0.0f, cTr.position.y - groundAhead - 1.5f);
    float targetLeadX = std::clamp(vel.x * 0.25f + 2.2f, 0.5f, 4.8f);
    float targetDist = 9.8f + std::clamp(m_speedKmh * 0.045f + airBoost * 0.50f, 0.0f, 4.6f);
    if (framing == CameraFraming::MenuRight) {
        targetLeadX = -1.9f;
        targetDist = 9.0f;
    } else if (framing == CameraFraming::GarageCenter) {
        targetLeadX = 0.0f;
        targetDist = 7.4f;
    }
    const float smoothLeadAlpha = 1.0f - std::exp(-dt * 4.5f);
    m_camLeadSmooth += (targetLeadX - m_camLeadSmooth) * smoothLeadAlpha;
    m_camX = cTr.position.x + m_camLeadSmooth;

    const float targetCamY = cTr.position.y + 1.05f + airBoost * 0.22f;
    const float smoothYAlpha = 1.0f - std::exp(-dt * 12.0f);
    m_camY += (targetCamY - m_camY) * smoothYAlpha;
    m_camDist += (targetDist - m_camDist) * (1.0f - std::exp(-dt * 4.0f));

    forge::gameplay::ParticleSystem::Update(dt, m_registry, &jobs);
}

forge::render::RenderCamera GameWorld::BuildCamera(float aspectRatio) const {
    forge::render::RenderCamera cam;
    cam.position = {m_camX, m_camY, m_camDist};
    const forge::math::Vec3 target{m_camX, m_camY - 0.35f, 0.0f};
    cam.view = glm::lookAt(cam.position, target, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    cam.proj = forge::math::PerspectiveReversedZ(glm::radians(41.0f), std::max(0.2f, aspectRatio),
                                                 0.08f, 220.0f);
    cam.nearClip = 0.08f;
    cam.farClip = 220.0f;
    return cam;
}

forge::render::RenderSettings GameWorld::BuildRenderSettings(bool lowPowerMode) const {
    const auto& stage = GetStages()[static_cast<std::size_t>(m_stageIdx)];
    forge::render::RenderSettings s;
    s.exposure = 0.90f;
    s.bloomIntensity = lowPowerMode ? 0.0f : 0.14f;
    s.ssaoStrength = lowPowerMode ? 0.0f : 0.35f;
    s.fogDensity = stage.fogDensity;
    s.fogColor = forge::math::Vec3(stage.fogColor);
    s.enableShadows = true;
    s.enableSsao = !lowPowerMode;
    s.enableBloom = !lowPowerMode;
    s.enableMsaa = !lowPowerMode;
    s.enableFxaa = true;
    return s;
}

float GameWorld::FuelFraction() const {
    return m_maxFuel > 0.0f ? std::clamp(m_fuel / m_maxFuel, 0.0f, 1.0f) : 0.0f;
}

float GameWorld::ChassisAngleDeg() const {
    if (!m_registry.Valid(m_chassisEntity)) {
        return 0.0f;
    }
    const auto& cRb = m_registry.Get<forge::physics::RigidBody2DComponent>(m_chassisEntity);
    return glm::degrees(m_physics.GetAngle(cRb));
}

forge::math::Vec2 GameWorld::VehiclePosition() const {
    if (!m_registry.Valid(m_chassisEntity)) {
        return {0.0f, 0.0f};
    }
    const auto& tr = m_registry.Get<forge::math::Transform>(m_chassisEntity);
    return {tr.position.x, tr.position.y};
}

void GameWorld::EnsureChunksAround(float centerX) {
    const int curChunk = static_cast<int>(std::floor(centerX / kChunkWidth));
    const int minChunk = curChunk - 1;
    const int maxChunk = curChunk + 3;

    for (int ci = minChunk; ci <= maxChunk; ++ci) {
        const bool exists = std::any_of(m_chunks.begin(), m_chunks.end(),
                                        [ci](const ChunkRecord& c) { return c.chunkIndex == ci; });
        if (!exists) {
            SpawnChunk(ci);
        }
    }
}

void GameWorld::SpawnChunk(int chunkIndex) {
    const float xStart = static_cast<float>(chunkIndex) * kChunkWidth;
    const float xEnd = xStart + kChunkWidth;
    const auto& stage = GetStages()[static_cast<std::size_t>(m_stageIdx)];

    ChunkRecord rec;
    rec.chunkIndex = chunkIndex;

    // 1. Box2D continuous terrain chain (with slight 0.5m overlap on right so adjacent chains stay seamless)
    std::vector<forge::math::Vec2> chainPts;
    constexpr float kPhysStep = 0.5f;
    const int nPts = static_cast<int>(std::round((xEnd - xStart) / kPhysStep)) + 1;
    chainPts.reserve(static_cast<std::size_t>(nPts));
    for (int i = 0; i <= nPts; ++i) {
        const float px = xStart + static_cast<float>(i) * kPhysStep;
        chainPts.push_back({px, EvaluateStageHeight(m_stageIdx, px)});
    }
    const float friction = stage.terrainFriction + 0.12f * static_cast<float>(m_tireLevel - 1);
    rec.physicsChain = m_physics.CreateTerrainChain(chainPts, friction, 0.04f);

    // 2. Renderable 2.5D PBR terrain chunk mesh
    if (m_renderer != nullptr) {
        const std::string meshKey =
            "peak_terrain_" + std::to_string(m_stageIdx) + "_" + std::to_string(chunkIndex);
        m_renderer->UploadMesh(meshKey, BuildTerrainChunkMesh(m_stageIdx, xStart, xEnd, 0.70f));

        rec.terrainEntity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(rec.terrainEntity);
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = meshKey;
        mr.materialPreset = "peak_terrain_mat_" + std::to_string(m_stageIdx);
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        mr.metallic = 0.0f;
        mr.roughness = stage.surfaceRoughness;
        mr.castShadow = true;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(rec.terrainEntity, std::move(mr));

        // Continuous parallax mountain ridge layers + roadside stage props
        {
            const std::string r1Key =
                "peak_ridge1_" + std::to_string(m_stageIdx) + "_" + std::to_string(chunkIndex);
            const forge::math::Vec4 nearTint =
                glm::mix(stage.rockColor * 1.45f, stage.fogColor * 0.72f, 0.48f);
            m_renderer->UploadMesh(
                r1Key, BuildBackdropRidgeMesh(m_stageIdx, xStart - 0.5f, xEnd + 0.5f, -24.0f, 1.0f,
                                              nearTint));
            auto ridge1 = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(ridge1);
            forge::assets::MeshRendererComponent r1Mr;
            r1Mr.meshPath = r1Key;
            r1Mr.roughness = 0.96f;
            r1Mr.castShadow = false;
            m_registry.Emplace<forge::assets::MeshRendererComponent>(ridge1, std::move(r1Mr));
            rec.decorEntities.push_back(ridge1);

            const std::string r2Key =
                "peak_ridge2_" + std::to_string(m_stageIdx) + "_" + std::to_string(chunkIndex);
            const forge::math::Vec4 farTint =
                glm::mix(stage.rockColor * 1.35f, stage.fogColor * 0.92f, 0.76f);
            m_renderer->UploadMesh(
                r2Key, BuildBackdropRidgeMesh(m_stageIdx + 7, xStart - 0.5f, xEnd + 0.5f, -44.0f,
                                              1.75f, farTint));
            auto ridge2 = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(ridge2);
            forge::assets::MeshRendererComponent r2Mr;
            r2Mr.meshPath = r2Key;
            r2Mr.roughness = 0.98f;
            r2Mr.castShadow = false;
            m_registry.Emplace<forge::assets::MeshRendererComponent>(ridge2, std::move(r2Mr));
            rec.decorEntities.push_back(ridge2);

            // Stylized roadside props (trees / cacti / crystals / beacons) behind road strip
            const std::string decorKey = "peak:decor_" + std::to_string(m_stageIdx);
            for (int dp = 0; dp < 2; ++dp) {
                const float px = xStart + 6.5f + static_cast<float>(dp) * 14.0f;
                const float py = EvaluateStageHeight(m_stageIdx, px);
                auto prop = m_registry.Create();
                const float propScale = 0.85f + 0.25f * static_cast<float>((chunkIndex + dp) & 1);
                m_registry.Emplace<forge::math::Transform>(
                    prop, forge::math::Transform{{px, py, -2.15f},
                                                 forge::math::Quat(1, 0, 0, 0),
                                                 {propScale, propScale, propScale}});
                forge::assets::MeshRendererComponent dMr;
                dMr.meshPath = decorKey;
                dMr.roughness = 0.72f;
                dMr.castShadow = true;
                m_registry.Emplace<forge::assets::MeshRendererComponent>(prop, std::move(dMr));
                rec.decorEntities.push_back(prop);
            }
        }

        // Milestone marker every 100m falling inside this chunk
        if (chunkIndex > 0) {
            for (int m = 100; m <= 5000; m += 100) {
                const float mx = static_cast<float>(m);
                if (mx >= xStart && mx < xEnd) {
                    const float my = EvaluateStageHeight(m_stageIdx, mx);
                    auto post = m_registry.Create();
                    m_registry.Emplace<forge::math::Transform>(
                        post, forge::math::Transform{{mx, my + 1.4f, -1.35f},
                                                     forge::math::Quat(1, 0, 0, 0),
                                                     {1.2f, 2.8f, 1.2f}});
                    forge::assets::MeshRendererComponent pMr;
                    pMr.meshPath = "peak:cylinder";
                    pMr.baseColor = {0.9f, 0.9f, 0.92f, 1.0f};
                    pMr.metallic = 0.8f;
                    pMr.roughness = 0.25f;
                    m_registry.Emplace<forge::assets::MeshRendererComponent>(post, std::move(pMr));
                    rec.decorEntities.push_back(post);

                    auto banner = m_registry.Create();
                    m_registry.Emplace<forge::math::Transform>(
                        banner, forge::math::Transform{{mx + 0.4f, my + 2.55f, -1.35f},
                                                       forge::math::Quat(1, 0, 0, 0),
                                                       {0.9f, 0.55f, 0.14f}});
                    forge::assets::MeshRendererComponent bMr;
                    bMr.meshPath = "peak:cube";
                    bMr.baseColor = {0.16f, 0.85f, 0.98f, 1.0f};
                    bMr.emissiveColor = {0.20f, 0.90f, 1.0f};
                    m_registry.Emplace<forge::assets::MeshRendererComponent>(banner, std::move(bMr));
                    rec.decorEntities.push_back(banner);
                }
            }
        }
    }

    // 3. Stream Coins & Fuel Canisters (deterministically placed on chunks >= 0 after x = 14)
    if (chunkIndex >= 0) {
        const float startOff = (chunkIndex == 0) ? 14.0f : xStart + 3.0f;
        const bool spawnFuel = (chunkIndex > 0) && ((chunkIndex % 3) == 0);

        if (spawnFuel) {
            const float fx = xStart + 14.0f;
            const float fy = EvaluateStageHeight(m_stageIdx, fx) + 0.95f;
            auto fEnt = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(fEnt, forge::math::Transform{{fx, fy, 0.0f}});
            forge::assets::MeshRendererComponent fMr;
            fMr.meshPath = "peak:fuel";
            fMr.metallic = 0.2f;
            fMr.roughness = 0.35f;
            fMr.emissiveColor = {0.25f, 0.04f, 0.02f};
            m_registry.Emplace<forge::assets::MeshRendererComponent>(fEnt, std::move(fMr));
            m_pickups.push_back({fx, fy, true, 0, false, fEnt});
            rec.pickupEntities.push_back(fEnt);
        }

        const int coinCount = 5;
        for (int k = 0; k < coinCount; ++k) {
            const float cx = startOff + static_cast<float>(k) * 3.2f;
            if (cx >= xEnd - 1.5f) {
                break;
            }
            if (spawnFuel && std::abs(cx - (xStart + 14.0f)) < 2.2f) {
                continue;
            }
            const float cy = EvaluateStageHeight(m_stageIdx, cx) + 0.90f +
                             (k == 2 ? 0.45f : 0.0f);
            const int val = (k == 2) ? 25 : 5;
            auto cEnt = m_registry.Create();
            const float scale = (val >= 25) ? 1.25f : 0.95f;
            m_registry.Emplace<forge::math::Transform>(
                cEnt,
                forge::math::Transform{{cx, cy, 0.0f}, forge::math::Quat(1, 0, 0, 0),
                                       {scale, scale, scale}});
            forge::assets::MeshRendererComponent cMr;
            cMr.meshPath = "peak:coin";
            cMr.metallic = 0.92f;
            cMr.roughness = 0.18f;
            cMr.emissiveColor = {0.35f, 0.24f, 0.02f};
            m_registry.Emplace<forge::assets::MeshRendererComponent>(cEnt, std::move(cMr));
            m_pickups.push_back({cx, cy, false, val, false, cEnt});
            rec.pickupEntities.push_back(cEnt);
        }
    }

    m_chunks.push_back(std::move(rec));
}

void GameWorld::PruneChunksBefore(float minX) {
    while (!m_chunks.empty()) {
        const float chunkEnd = static_cast<float>(m_chunks.front().chunkIndex + 1) * kChunkWidth;
        if (chunkEnd >= minX) {
            break;
        }
        auto& ch = m_chunks.front();
        m_physics.DestroyTerrainChain(ch.physicsChain);
        if (m_registry.Valid(ch.terrainEntity)) {
            m_registry.Destroy(ch.terrainEntity);
        }
        for (auto e : ch.decorEntities) {
            if (m_registry.Valid(e)) m_registry.Destroy(e);
        }
        for (auto e : ch.pickupEntities) {
            if (m_registry.Valid(e)) m_registry.Destroy(e);
        }
        m_chunks.pop_front();
    }

    m_pickups.erase(std::remove_if(m_pickups.begin(), m_pickups.end(),
                                   [minX](const PickupData& p) {
                                       return p.collected || p.x < minX;
                                   }),
                    m_pickups.end());
}

void GameWorld::AddPopup(const std::string& text, const forge::math::Vec4& color) {
    m_popups.push_back({text, color, 0.0f, 1.55f});
    while (m_popups.size() > 5) {
        m_popups.pop_front();
    }
}

void GameWorld::SpawnBurstParticles(const forge::math::Vec3& pos,
                                    const forge::math::Vec4& color,
                                    int count,
                                    float speed) {
    if (!m_registry.Valid(m_burstEmitterEntity)) {
        return;
    }
    auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_burstEmitterEntity);
    em.speedMin = speed * 0.45f;
    em.speedMax = speed;
    em.colorGradient = {
        {0.0f, color},
        {0.55f, color},
        {1.0f, {color.r, color.g, color.b, 0.0f}},
    };
    forge::gameplay::ParticleSystem::EmitBurst(em, pos, static_cast<std::uint32_t>(std::max(1, count)));
}

} // namespace peak_climber
