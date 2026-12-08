#include "apex_drop/ApexWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"
#include "forge/gameplay/Particles.hpp"

#include <algorithm>
#include <cmath>

namespace apex_drop {

namespace {

constexpr float kEyeHeight = 1.52f;
constexpr float kActorRadius = 0.45f;
constexpr float kActorHeight = 1.80f;

std::uint32_t NextRng(std::uint32_t& state) {
    state = state * 1664525U + 1013904223U;
    return state;
}

float RngUnit(std::uint32_t& state) {
    return static_cast<float>(NextRng(state) & 0xFFFFU) / 65535.0f;
}

std::string LootDisplayName(LootType t) {
    switch (t) {
    case LootType::WeaponSmg: return "Viper SMG";
    case LootType::WeaponRifle: return "Apex AR-15";
    case LootType::WeaponShotgun: return "Breacher SG";
    case LootType::AmmoCrate: return "Ammo Crate";
    case LootType::Vest: return "Kevlar Vest (+50 Shield)";
    case LootType::Medkit: return "Field Medkit (+40 HP)";
    default: return "Supply Crate";
    }
}

void ApplyLootToActor(CombatantState& actor, LootType t) {
    switch (t) {
    case LootType::WeaponSmg:
        actor.weapon = WeaponType::Smg;
        actor.ammoInMag = GetWeaponSpec(WeaponType::Smg).magSize;
        actor.reserveAmmo += 90;
        actor.reloadTimer = 0.0f;
        break;
    case LootType::WeaponRifle:
        actor.weapon = WeaponType::Rifle;
        actor.ammoInMag = GetWeaponSpec(WeaponType::Rifle).magSize;
        actor.reserveAmmo += 84;
        actor.reloadTimer = 0.0f;
        break;
    case LootType::WeaponShotgun:
        actor.weapon = WeaponType::Shotgun;
        actor.ammoInMag = GetWeaponSpec(WeaponType::Shotgun).magSize;
        actor.reserveAmmo += 24;
        actor.reloadTimer = 0.0f;
        break;
    case LootType::AmmoCrate:
        actor.reserveAmmo += GetWeaponSpec(actor.weapon).magSize * 2;
        break;
    case LootType::Vest:
        actor.shield = 50;
        break;
    case LootType::Medkit:
        actor.medkits = std::min(5, actor.medkits + 1);
        break;
    }
}

} // namespace

void ApexWorld::AttachRenderer(forge::render::Renderer* renderer) {
    m_renderer = renderer;
    if (m_renderer == nullptr) return;

    m_renderer->UploadMaterial("apex:island_mat", CreateIslandMaterial());
    m_renderer->UploadMaterial("apex:storm_mat", CreateStormWallMaterial());

    m_renderer->UploadMesh("apex:water", BuildWaterMesh());
    m_renderer->UploadMesh("apex:glider", BuildGliderMesh());
    m_renderer->UploadMesh("apex:storm", BuildStormWallMesh(64));
    m_renderer->UploadMesh("apex:trooper_player",
                           BuildTrooperMesh({0.16f, 0.58f, 0.98f, 1.0f}));
    m_renderer->UploadMesh("apex:trooper_bot0",
                           BuildTrooperMesh({0.94f, 0.28f, 0.24f, 1.0f}));
    m_renderer->UploadMesh("apex:trooper_bot1",
                           BuildTrooperMesh({0.96f, 0.68f, 0.16f, 1.0f}));
    m_renderer->UploadMesh("apex:trooper_bot2",
                           BuildTrooperMesh({0.74f, 0.30f, 0.90f, 1.0f}));

    m_renderer->UploadMesh("apex:loot_smg", BuildLootBeaconMesh(LootType::WeaponSmg));
    m_renderer->UploadMesh("apex:loot_rifle", BuildLootBeaconMesh(LootType::WeaponRifle));
    m_renderer->UploadMesh("apex:loot_shotgun", BuildLootBeaconMesh(LootType::WeaponShotgun));
    m_renderer->UploadMesh("apex:loot_ammo", BuildLootBeaconMesh(LootType::AmmoCrate));
    m_renderer->UploadMesh("apex:loot_vest", BuildLootBeaconMesh(LootType::Vest));
    m_renderer->UploadMesh("apex:loot_medkit", BuildLootBeaconMesh(LootType::Medkit));

    auto tracerMesh = forge::assets::CreateCubeMesh(0.14f);
    for (auto& v : tracerMesh.vertices) {
        v.color = {1.0f, 0.86f, 0.24f, 1.0f};
    }
    m_renderer->UploadMesh("apex:tracer", tracerMesh);
}

void ApexWorld::Shutdown() {
    m_netSession.Shutdown();
    m_snapshotBuf.Clear();
    m_actors.clear();
    m_pickups.clear();
    m_tracers.clear();
    m_registry = forge::ecs::Registry{};
    m_sunEntity = forge::ecs::kNullEntity;
    m_stormEntity = forge::ecs::kNullEntity;
    m_burstEmitter = forge::ecs::kNullEntity;
}

void ApexWorld::StartMatch(const ApexSaveData& save,
                           NetMode netMode,
                           const std::string& hostIp,
                           std::uint16_t port) {
    (void)save;
    Shutdown();

    m_netMode = netMode;
    m_netBroadcastAccum = 0.0f;
    m_netSeq = 0;
    m_clientSeq = 0;
    if (m_netMode == NetMode::HostLan) {
        m_netSession.StartHost(port);
    } else if (m_netMode == NetMode::ClientLan) {
        m_netSession.ConnectClient(hostIp, port);
    }

    m_matchTime = 0.0f;
    m_bobTime = 0.0f;
    m_stormDmgAccum = 0.0f;
    m_matchOver = false;
    m_playerWon = false;
    m_placement = kMaxBots + 1;
    m_rngState = 99173U;
    m_camPitch = -0.24f;
    m_nearLootLabel.clear();

    m_layout = BuildIslandLayout(202608U);
    if (m_renderer != nullptr) {
        m_renderer->UploadMesh("apex:terrain", BuildTerrainMesh(m_layout.seed));
        m_renderer->UploadMesh("apex:structures", BuildStructuresMesh(m_layout));
        m_renderer->UploadMesh("apex:foliage", BuildPalmFoliageMesh(m_layout, m_layout.seed));
    }

    m_storm = StormZone{};

    // Spawn 16 combatants: index 0 = player dropping in on parachute
    m_actors.resize(static_cast<std::size_t>(kMaxBots + 1));
    {
        auto& p = m_actors[0];
        p.id = 0;
        p.isPlayer = true;
        p.x = 0.0f;
        p.z = 34.0f;
        p.y = EvaluateIslandHeight(p.x, p.z, m_layout.seed) + 28.0f;
        p.vy = -4.0f;
        p.yaw = 0.0f;
        p.hp = 100;
        p.shield = 25;
        p.medkits = 1;
        p.alive = true;
        p.grounded = false;
        p.parachuting = true;
        p.weapon = WeaponType::Pistol;
        p.ammoInMag = GetWeaponSpec(WeaponType::Pistol).magSize;
        p.reserveAmmo = 48;
    }

    // 15 AI bots seeded around tactical drop compounds & hills
    const forge::math::Vec2 botSpots[kMaxBots] = {
        {-2.0f, 12.0f},  {4.0f, -10.0f},  {-18.0f, 8.0f},  {18.0f, 10.0f}, {0.0f, -32.0f},
        {32.0f, 0.0f},   {-34.0f, 2.0f},  {10.0f, 36.0f},  {24.0f, -20.0f},{-24.0f, -22.0f},
        {24.0f, 22.0f},  {-24.0f, 26.0f}, {44.0f, -14.0f}, {-42.0f, -12.0f},{0.0f, 52.0f},
    };
    const WeaponType botLoadouts[4] = {
        WeaponType::Pistol, WeaponType::Smg, WeaponType::Rifle, WeaponType::Shotgun};
    for (int i = 0; i < kMaxBots; ++i) {
        auto& b = m_actors[static_cast<std::size_t>(i + 1)];
        b.id = static_cast<std::uint32_t>(i + 1);
        b.isPlayer = false;
        b.x = botSpots[i].x;
        b.z = botSpots[i].y;
        b.y = EvaluateIslandHeight(b.x, b.z, m_layout.seed) + 0.02f;
        b.yaw = RngUnit(m_rngState) * 6.28318f;
        b.hp = 100;
        b.shield = (i % 3 == 0) ? 25 : 0;
        b.medkits = 1;
        b.alive = true;
        b.grounded = true;
        b.parachuting = false;
        b.weapon = botLoadouts[static_cast<std::size_t>(i % 4)];
        b.ammoInMag = GetWeaponSpec(b.weapon).magSize;
        b.reserveAmmo = 120;
        b.aiDecisionTimer = static_cast<float>(i % 5) * 0.22f;
    }

    // Spawn 26 ground loot pickups near drop path, warehouse, watchtowers, crates
    struct LootSpawn {
        float x, z;
        LootType t;
    };
    const LootSpawn lootTable[26] = {
        {0.0f, 22.0f, LootType::WeaponRifle},   {2.5f, 18.0f, LootType::Vest},
        {-2.5f, 16.0f, LootType::WeaponSmg},    {0.0f, 10.0f, LootType::Medkit},
        {0.0f, 0.0f, LootType::WeaponRifle},    {3.0f, -3.5f, LootType::WeaponShotgun},
        {-3.5f, 3.0f, LootType::AmmoCrate},     {5.0f, 2.0f, LootType::Vest},
        {-5.0f, -2.0f, LootType::Medkit},       {0.0f, -35.0f, LootType::WeaponRifle},
        {35.0f, 4.0f, LootType::WeaponShotgun}, {-37.0f, 6.0f, LootType::WeaponSmg},
        {8.0f, 39.0f, LootType::Vest},          {14.0f, -15.0f, LootType::Medkit},
        {-15.0f, -17.0f, LootType::AmmoCrate},  {16.0f, 18.0f, LootType::WeaponSmg},
        {-16.0f, 21.0f, LootType::WeaponRifle}, {27.0f, -21.0f, LootType::Vest},
        {-27.0f, -23.0f, LootType::Medkit},     {28.0f, 21.0f, LootType::WeaponShotgun},
        {-28.0f, 25.0f, LootType::AmmoCrate},   {42.0f, -17.0f, LootType::WeaponRifle},
        {-43.0f, -15.0f, LootType::Medkit},     {22.0f, -41.0f, LootType::Vest},
        {-19.0f, -44.0f, LootType::WeaponSmg},  {46.0f, 24.0f, LootType::AmmoCrate},
    };
    m_pickups.reserve(26);
    for (std::size_t i = 0; i < 26ULL; ++i) {
        LootPickup lp;
        lp.id = static_cast<std::uint32_t>(i);
        lp.type = lootTable[i].t;
        lp.x = lootTable[i].x;
        lp.z = lootTable[i].z;
        lp.y = EvaluateIslandHeight(lp.x, lp.z, m_layout.seed) + 0.12f;
        lp.collected = false;
        m_pickups.push_back(lp);
    }

    m_tracers.resize(24);
    BuildEntities();
}

void ApexWorld::BuildEntities() {
    // Key tropical sunlight
    m_sunEntity = m_registry.Create();
    {
        forge::math::Transform lt;
        lt.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.42f, -0.78f, -0.46f)),
                                      forge::math::Vec3(0.0f, 1.0f, 0.0f));
        m_registry.Emplace<forge::math::Transform>(m_sunEntity, lt);
        forge::assets::LightComponent lc;
        lc.type = forge::assets::LightType::Directional;
        lc.color = {1.0f, 0.95f, 0.86f};
        lc.intensity = 3.0f;
        lc.castShadow = true;
        m_registry.Emplace<forge::assets::LightComponent>(m_sunEntity, lc);
    }

    if (m_renderer == nullptr) return;

    auto addStatic = [&](const char* meshKey, const char* matKey, float roughness, bool shadow) {
        auto e = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(e);
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = meshKey;
        if (matKey != nullptr) mr.materialPreset = matKey;
        mr.roughness = roughness;
        mr.metallic = 0.05f;
        mr.castShadow = shadow;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
        return e;
    };

    addStatic("apex:terrain", "apex:island_mat", 0.86f, true);
    addStatic("apex:structures", "apex:island_mat", 0.62f, true);
    addStatic("apex:foliage", "apex:island_mat", 0.78f, true);
    addStatic("apex:water", nullptr, 0.16f, false);

    // Storm perimeter cylinder ring
    m_stormEntity = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(
        m_stormEntity,
        forge::math::Transform{{m_storm.centerX, 0.0f, m_storm.centerZ},
                               forge::math::Quat{1.0f, 0.0f, 0.0f, 0.0f},
                               {m_storm.currentRadius, 1.0f, m_storm.currentRadius}});
    {
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "apex:storm";
        mr.materialPreset = "apex:storm_mat";
        mr.emissiveColor = {0.20f, 0.72f, 1.0f};
        mr.castShadow = false;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(m_stormEntity, std::move(mr));
    }

    // Combatant visuals + parachute glider attachment
    const char* botMeshes[3] = {"apex:trooper_bot0", "apex:trooper_bot1", "apex:trooper_bot2"};
    for (std::size_t i = 0; i < m_actors.size(); ++i) {
        auto& a = m_actors[i];
        a.meshEntity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(
            a.meshEntity,
            forge::math::Transform{{a.x, a.y, a.z},
                                   glm::angleAxis(-a.yaw, forge::math::Vec3(0.0f, 1.0f, 0.0f)),
                                   {1.0f, 1.0f, 1.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = a.isPlayer ? "apex:trooper_player" : botMeshes[(i - 1ULL) % 3ULL];
        mr.metallic = 0.25f;
        mr.roughness = 0.45f;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(a.meshEntity, std::move(mr));

        if (a.isPlayer) {
            a.gliderEntity = m_registry.Create();
            m_registry.Emplace<forge::math::Transform>(
                a.gliderEntity,
                forge::math::Transform{{a.x, a.y, a.z},
                                       glm::angleAxis(-a.yaw, forge::math::Vec3(0.0f, 1.0f, 0.0f)),
                                       a.parachuting ? forge::math::Vec3{1.0f, 1.0f, 1.0f}
                                                     : forge::math::Vec3{0.0f, 0.0f, 0.0f}});
            forge::assets::MeshRendererComponent gmr;
            gmr.meshPath = "apex:glider";
            gmr.roughness = 0.50f;
            m_registry.Emplace<forge::assets::MeshRendererComponent>(a.gliderEntity, std::move(gmr));
        }
    }

    // Loot pickups
    auto lootMeshFor = [](LootType t) -> const char* {
        switch (t) {
        case LootType::WeaponSmg: return "apex:loot_smg";
        case LootType::WeaponRifle: return "apex:loot_rifle";
        case LootType::WeaponShotgun: return "apex:loot_shotgun";
        case LootType::AmmoCrate: return "apex:loot_ammo";
        case LootType::Vest: return "apex:loot_vest";
        case LootType::Medkit: return "apex:loot_medkit";
        default: return "apex:loot_ammo";
        }
    };
    for (auto& lp : m_pickups) {
        lp.entity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(lp.entity,
                                                   forge::math::Transform{{lp.x, lp.y, lp.z}});
        forge::assets::MeshRendererComponent lmr;
        lmr.meshPath = lootMeshFor(lp.type);
        lmr.metallic = 0.2f;
        lmr.roughness = 0.4f;
        lmr.emissiveColor = {0.16f, 0.20f, 0.24f};
        m_registry.Emplace<forge::assets::MeshRendererComponent>(lp.entity, std::move(lmr));
    }

    // Tracer pool
    for (auto& tr : m_tracers) {
        tr.entity = m_registry.Create();
        m_registry.Emplace<forge::math::Transform>(
            tr.entity,
            forge::math::Transform{{0.0f, -100.0f, 0.0f},
                                   forge::math::Quat{1.0f, 0.0f, 0.0f, 0.0f},
                                   {0.0f, 0.0f, 0.0f}});
        forge::assets::MeshRendererComponent tmr;
        tmr.meshPath = "apex:tracer";
        tmr.emissiveColor = {1.0f, 0.85f, 0.24f};
        tmr.castShadow = false;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(tr.entity, std::move(tmr));
    }

    // Spark/impact burst particle emitter
    m_burstEmitter = m_registry.Create();
    m_registry.Emplace<forge::math::Transform>(m_burstEmitter);
    forge::gameplay::ParticleEmitterComponent pem;
    forge::gameplay::ParticleSystem::ApplyPreset(pem, forge::gameplay::ParticlePreset::Sparks);
    pem.emitting = false;
    pem.loop = false;
    pem.ratePerSec = 0.0f;
    pem.maxParticles = 256;
    m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter, std::move(pem));
}

bool ApexWorld::SegmentBlocked(float x0, float y0, float z0,
                               float x1, float y1, float z1) const {
    const int kSteps = 10;
    for (int i = 1; i < kSteps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSteps);
        const float px = x0 + (x1 - x0) * t;
        const float py = y0 + (y1 - y0) * t;
        const float pz = z0 + (z1 - z0) * t;
        if (py < EvaluateIslandHeight(px, pz, m_layout.seed) - 0.1f) {
            return true;
        }
        for (const auto& obs : m_layout.obstacles) {
            if (px >= obs.cx - obs.halfX && px <= obs.cx + obs.halfX &&
                pz >= obs.cz - obs.halfZ && pz <= obs.cz + obs.halfZ &&
                py >= obs.baseY && py <= obs.baseY + obs.height) {
                return true;
            }
        }
    }
    return false;
}

void ApexWorld::MoveCombatant(CombatantState& c, float wishX, float wishZ, float dt) {
    if (!c.alive) return;

    const float spd =
        c.parachuting ? 12.5f : (c.isPlayer ? 7.4f : 5.4f);
    const float nextX = std::clamp(c.x + wishX * spd * dt, -kIslandHalfExtent + 4.0f,
                                   kIslandHalfExtent - 4.0f);
    const float nextZ = std::clamp(c.z + wishZ * spd * dt, -kIslandHalfExtent + 4.0f,
                                   kIslandHalfExtent - 4.0f);

    auto blockedAt = [&](float tx, float tz, float ty) -> bool {
        for (const auto& obs : m_layout.obstacles) {
            if (ty < obs.baseY + obs.height - 0.2f &&
                std::abs(tx - obs.cx) < obs.halfX + kActorRadius &&
                std::abs(tz - obs.cz) < obs.halfZ + kActorRadius) {
                return true;
            }
        }
        return false;
    };

    if (!blockedAt(nextX, c.z, c.y)) c.x = nextX;
    if (!blockedAt(c.x, nextZ, c.y)) c.z = nextZ;

    if (c.parachuting) {
        c.vy = std::max(-6.2f, c.vy - 9.0f * dt);
    } else {
        c.vy = std::max(-28.0f, c.vy - 24.0f * dt);
    }
    c.y += c.vy * dt;

    const float floorY = std::max(kWaterLevel + 0.05f, EvaluateIslandHeight(c.x, c.z, m_layout.seed));
    if (c.y <= floorY) {
        c.y = floorY;
        c.vy = 0.0f;
        c.grounded = true;
        c.parachuting = false;
    } else {
        c.grounded = false;
    }
}

void ApexWorld::ApplyDamage(CombatantState& victim,
                            std::uint32_t attackerId,
                            int rawDamage,
                            ApexFrameEvents& ev) {
    if (!victim.alive || rawDamage <= 0) return;

    int rem = rawDamage;
    if (victim.shield > 0) {
        const int absorbed = std::min(victim.shield, rem);
        victim.shield -= absorbed;
        rem -= absorbed;
    }
    victim.hp -= rem;
    if (victim.isPlayer) {
        ev.playerDamaged = true;
    } else if (attackerId == 0U) {
        ev.hitEnemy = true;
    }

    if (victim.hp <= 0) {
        victim.hp = 0;
        victim.alive = false;
        victim.parachuting = false;
        const int remainAlive = AliveCount();
        if (victim.isPlayer) {
            m_placement = remainAlive + 1;
            m_matchOver = true;
            m_playerWon = false;
            ev.eliminated = true;
        } else {
            if (attackerId < m_actors.size()) {
                m_actors[attackerId].kills += 1;
            }
            if (attackerId == 0U) {
                ev.eliminatedEnemy = true;
                ev.killFeedText = "ELIMINATED BOT-" + std::to_string(victim.id) + " [" +
                                  GetWeaponSpec(m_actors[0].weapon).shortTag + "]";
            } else {
                ev.killFeedText = "BOT-" + std::to_string(attackerId) + " ELIMINATED BOT-" +
                                  std::to_string(victim.id);
            }
            if (remainAlive <= 1 && m_actors[0].alive) {
                m_placement = 1;
                m_matchOver = true;
                m_playerWon = true;
                ev.victory = true;
            }
        }
    }
}

void ApexWorld::TryFireWeapon(CombatantState& shooter,
                              const forge::math::Vec3& aimDir,
                              ApexFrameEvents& ev) {
    if (!shooter.alive || shooter.parachuting || shooter.fireCooldown > 0.0f ||
        shooter.reloadTimer > 0.0f) {
        return;
    }
    const auto& spec = GetWeaponSpec(shooter.weapon);
    if (shooter.ammoInMag <= 0) {
        if (shooter.reserveAmmo > 0) {
            shooter.reloadTimer = spec.reloadSec;
            if (shooter.isPlayer) ev.reloaded = true;
        }
        return;
    }

    shooter.ammoInMag -= 1;
    shooter.fireCooldown = spec.fireInterval;
    if (shooter.isPlayer) {
        ev.fired = true;
        ev.weaponFired = shooter.weapon;
    }

    const forge::math::Vec3 dir = glm::normalize(aimDir);
    const forge::math::Vec3 muz{shooter.x, shooter.y + 1.18f, shooter.z};

    for (int pel = 0; pel < spec.pellets; ++pel) {
        const float sx = (RngUnit(m_rngState) - 0.5f) * 2.0f * spec.spreadRad;
        const float sy = (RngUnit(m_rngState) - 0.5f) * 2.0f * spec.spreadRad;
        const forge::math::Vec3 shotDir =
            glm::normalize(dir + forge::math::Vec3(sx, sy * 0.5f, sx * 0.6f));

        for (auto& tr : m_tracers) {
            if (!tr.active) {
                tr.active = true;
                tr.x = muz.x + shotDir.x * 0.65f;
                tr.y = muz.y + shotDir.y * 0.65f;
                tr.z = muz.z + shotDir.z * 0.65f;
                tr.vx = shotDir.x * spec.projSpeed;
                tr.vy = shotDir.y * spec.projSpeed;
                tr.vz = shotDir.z * spec.projSpeed;
                tr.ownerId = shooter.id;
                tr.damage = spec.damage;
                tr.ttl = spec.range / spec.projSpeed;
                break;
            }
        }
    }

    if (m_burstEmitter != forge::ecs::kNullEntity && m_registry.Valid(m_burstEmitter)) {
        auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter);
        forge::gameplay::ParticleSystem::EmitBurst(em, muz + dir * 0.7f, 6U);
    }
}

void ApexWorld::UpdateBots(float dt, ApexFrameEvents& ev) {
    for (std::size_t i = 1ULL; i < m_actors.size(); ++i) {
        auto& bot = m_actors[i];
        if (!bot.alive) continue;

        bot.fireCooldown = std::max(0.0f, bot.fireCooldown - dt);
        if (bot.reloadTimer > 0.0f) {
            bot.reloadTimer -= dt;
            if (bot.reloadTimer <= 0.0f) {
                bot.reloadTimer = 0.0f;
                const int need = GetWeaponSpec(bot.weapon).magSize - bot.ammoInMag;
                const int take = std::min(need, bot.reserveAmmo);
                bot.ammoInMag += take;
                bot.reserveAmmo -= take;
            }
        }

        // Find closest visible enemy
        std::size_t targetIdx = m_actors.size();
        float bestDistSq = 46.0f * 46.0f;
        for (std::size_t j = 0ULL; j < m_actors.size(); ++j) {
            if (j == i || !m_actors[j].alive) continue;
            const float dx = m_actors[j].x - bot.x;
            const float dz = m_actors[j].z - bot.z;
            const float d2 = dx * dx + dz * dz;
            if (d2 < bestDistSq) {
                if (!SegmentBlocked(bot.x, bot.y + 1.25f, bot.z,
                                    m_actors[j].x, m_actors[j].y + 1.25f, m_actors[j].z)) {
                    bestDistSq = d2;
                    targetIdx = j;
                }
            }
        }

        // Collect nearby ground loot if convenient
        for (auto& lp : m_pickups) {
            if (lp.collected) continue;
            const float dx = lp.x - bot.x;
            const float dz = lp.z - bot.z;
            if (dx * dx + dz * dz < 2.2f * 2.2f) {
                lp.collected = true;
                ApplyLootToActor(bot, lp.type);
            }
        }

        float wishX = 0.0f;
        float wishZ = 0.0f;

        if (targetIdx < m_actors.size()) {
            const auto& tgt = m_actors[targetIdx];
            const float dx = tgt.x - bot.x;
            const float dy = (tgt.y + 1.0f) - (bot.y + 1.18f);
            const float dz = tgt.z - bot.z;
            bot.yaw = std::atan2(dx, -dz);
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d > 14.0f) {
                wishX = dx / std::max(0.1f, d);
                wishZ = dz / std::max(0.1f, d);
            } else if (d < 6.0f) {
                wishX = -dz / std::max(0.1f, d);
                wishZ = dx / std::max(0.1f, d);
            }
            if (bot.fireCooldown <= 0.0f && bot.reloadTimer <= 0.0f) {
                const float err = (RngUnit(m_rngState) - 0.5f) * 0.14f;
                const forge::math::Vec3 aim{dx + err * d, dy, dz - err * d};
                TryFireWeapon(bot, aim, ev);
            }
        } else {
            // GridPathfinder move into Safe Zone or patrol tactical center
            bot.aiDecisionTimer -= dt;
            if (bot.aiDecisionTimer <= 0.0f || bot.pathIdx >= bot.path.size()) {
                bot.aiDecisionTimer = 1.4f + RngUnit(m_rngState) * 0.8f;
                const float ang = RngUnit(m_rngState) * 6.28318f;
                const float rad =
                    std::min(m_storm.currentRadius * 0.65f, 48.0f) * RngUnit(m_rngState);
                const float gx = m_storm.centerX + std::cos(ang) * rad;
                const float gz = m_storm.centerZ + std::sin(ang) * rad;
                bot.path =
                    m_layout.pathfinder.FindPath(WorldToNavCell(bot.x, bot.z), WorldToNavCell(gx, gz));
                bot.pathIdx = (bot.path.size() > 1ULL) ? 1ULL : 0ULL;
            }

            if (bot.pathIdx < bot.path.size()) {
                const auto wp = NavCellToWorld(bot.path[bot.pathIdx]);
                const float dx = wp.x - bot.x;
                const float dz = wp.y - bot.z;
                const float d = std::sqrt(dx * dx + dz * dz);
                if (d < 1.2f) {
                    bot.pathIdx += 1ULL;
                } else {
                    wishX = dx / d;
                    wishZ = dz / d;
                    bot.yaw = std::atan2(wishX, -wishZ);
                }
            }
        }

        MoveCombatant(bot, wishX, wishZ, dt);
    }
}

void ApexWorld::UpdateProjectiles(float dt, ApexFrameEvents& ev) {
    for (auto& tr : m_tracers) {
        if (!tr.active) continue;
        tr.ttl -= dt;
        if (tr.ttl <= 0.0f) {
            tr.active = false;
            continue;
        }
        const float nx = tr.x + tr.vx * dt;
        const float ny = tr.y + tr.vy * dt;
        const float nz = tr.z + tr.vz * dt;

        if (ny <= EvaluateIslandHeight(nx, nz, m_layout.seed)) {
            tr.active = false;
            continue;
        }

        bool blocked = false;
        for (const auto& obs : m_layout.obstacles) {
            if (nx >= obs.cx - obs.halfX && nx <= obs.cx + obs.halfX &&
                nz >= obs.cz - obs.halfZ && nz <= obs.cz + obs.halfZ &&
                ny >= obs.baseY && ny <= obs.baseY + obs.height) {
                blocked = true;
                break;
            }
        }
        if (blocked) {
            tr.active = false;
            continue;
        }

        for (std::size_t ai = 0ULL; ai < m_actors.size(); ++ai) {
            auto& tgt = m_actors[ai];
            if (!tgt.alive || tgt.id == tr.ownerId) continue;
            const float dx = nx - tgt.x;
            const float dz = nz - tgt.z;
            if (dx * dx + dz * dz <= (kActorRadius + 0.25f) * (kActorRadius + 0.25f) &&
                ny >= tgt.y && ny <= tgt.y + kActorHeight) {
                ApplyDamage(tgt, tr.ownerId, tr.damage, ev);
                if (m_burstEmitter != forge::ecs::kNullEntity && m_registry.Valid(m_burstEmitter)) {
                    auto& em =
                        m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_burstEmitter);
                    forge::gameplay::ParticleSystem::EmitBurst(em, {nx, ny, nz}, 10U);
                }
                tr.active = false;
                break;
            }
        }

        if (tr.active) {
            tr.x = nx;
            tr.y = ny;
            tr.z = nz;
        }
    }
}

void ApexWorld::UpdateStorm(float dt, ApexFrameEvents& ev) {
    if (m_storm.holdTimer > 0.0f) {
        m_storm.holdTimer -= dt;
    } else if (m_storm.currentRadius > m_storm.targetRadius) {
        m_storm.currentRadius = std::max(m_storm.targetRadius, m_storm.currentRadius - 3.6f * dt);
    } else if (m_storm.stage < 4) {
        m_storm.stage += 1;
        constexpr float kNextRadii[5] = {86.0f, 58.0f, 36.0f, 20.0f, 9.0f};
        m_storm.targetRadius = kNextRadii[static_cast<std::size_t>(std::min(m_storm.stage, 4))];
        m_storm.holdTimer = 10.0f;
        m_storm.dps += 3.0f;
    }

    m_stormDmgAccum += dt;
    if (m_stormDmgAccum >= 1.0f) {
        m_stormDmgAccum -= 1.0f;
        for (auto& a : m_actors) {
            if (!a.alive) continue;
            const float dx = a.x - m_storm.centerX;
            const float dz = a.z - m_storm.centerZ;
            if (std::sqrt(dx * dx + dz * dz) > m_storm.currentRadius) {
                ApplyDamage(a, 9999U, static_cast<int>(std::round(m_storm.dps)), ev);
            }
        }
    }
}

void ApexWorld::SyncNetworking(float dt, const ApexInput& input) {
    if (m_netMode == NetMode::Solo || !m_netSession.IsActive()) return;

    std::vector<forge::net::NetWorldPacket> snaps;
    std::vector<forge::net::ClientInputPacket> ins;
    m_netSession.PollPackets(snaps, ins);

    if (m_netMode == NetMode::HostLan) {
        m_netBroadcastAccum += dt;
        if (m_netBroadcastAccum >= 0.05f) {
            m_netBroadcastAccum -= 0.05f;
            forge::net::NetWorldPacket pkt;
            pkt.sequence = ++m_netSeq;
            pkt.serverTime = m_matchTime;
            pkt.safeZoneRadius = m_storm.currentRadius;
            for (const auto& a : m_actors) {
                forge::net::ActorSnapshotState st;
                st.entityId = a.id;
                st.x = a.x;
                st.y = a.y;
                st.z = a.z;
                st.yaw = a.yaw;
                st.hp = static_cast<std::uint8_t>(std::clamp(a.hp, 0, 100));
                st.alive = a.alive ? 1U : 0U;
                st.weaponId = static_cast<std::uint8_t>(a.weapon);
                st.flags = a.parachuting ? 1U : 0U;
                pkt.actors.push_back(st);
            }
            m_netSession.BroadcastSnapshot(pkt);
        }
    } else if (m_netMode == NetMode::ClientLan) {
        forge::net::ClientInputPacket cip;
        cip.clientSeq = ++m_clientSeq;
        cip.moveX = (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
        cip.moveZ = (input.forward ? 1.0f : 0.0f) - (input.backward ? 1.0f : 0.0f);
        cip.yaw = m_actors[0].yaw;
        cip.fire = input.fireHeld ? 1U : 0U;
        cip.jump = input.jumpPressed ? 1U : 0U;
        m_netSession.SendInput(cip);

        for (const auto& wp : snaps) {
            m_snapshotBuf.PushSnapshot(wp);
            m_storm.currentRadius = wp.safeZoneRadius;
        }
        for (std::size_t i = 1ULL; i < m_actors.size(); ++i) {
            forge::net::ActorSnapshotState st;
            if (m_snapshotBuf.SampleActor(m_actors[i].id, m_matchTime, st)) {
                m_actors[i].x = st.x;
                m_actors[i].y = st.y;
                m_actors[i].z = st.z;
                m_actors[i].yaw = st.yaw;
                m_actors[i].hp = static_cast<int>(st.hp);
                m_actors[i].alive = (st.alive != 0U);
            }
        }
    }
}

ApexFrameEvents ApexWorld::Step(float dt, const ApexInput& input) {
    ApexFrameEvents ev;
    if (m_matchOver) {
        return ev;
    }

    m_matchTime += dt;
    auto& p = m_actors[0];
    p.yaw -= input.lookYawDelta;
    m_camPitch = std::clamp(m_camPitch + input.lookPitchDelta, -0.78f, 0.58f);

    if (p.alive) {
        p.fireCooldown = std::max(0.0f, p.fireCooldown - dt);
        if (p.reloadTimer > 0.0f) {
            p.reloadTimer -= dt;
            if (p.reloadTimer <= 0.0f) {
                p.reloadTimer = 0.0f;
                const int need = GetWeaponSpec(p.weapon).magSize - p.ammoInMag;
                const int take = std::min(need, p.reserveAmmo);
                p.ammoInMag += take;
                p.reserveAmmo -= take;
            }
        }

        if (input.selectSlot >= 0 && input.selectSlot < static_cast<int>(WeaponType::Count)) {
            p.weapon = static_cast<WeaponType>(input.selectSlot);
            p.reloadTimer = 0.0f;
        }

        if (input.reloadPressed && p.reloadTimer <= 0.0f &&
            p.ammoInMag < GetWeaponSpec(p.weapon).magSize && p.reserveAmmo > 0) {
            p.reloadTimer = GetWeaponSpec(p.weapon).reloadSec;
            ev.reloaded = true;
        }

        if (input.medkitPressed && p.medkits > 0 && p.hp < 100) {
            p.medkits -= 1;
            p.hp = std::min(100, p.hp + 40);
            ev.healed = true;
        }

        const float fwdX = std::sin(p.yaw);
        const float fwdZ = -std::cos(p.yaw);
        const float rightX = std::cos(p.yaw);
        const float rightZ = std::sin(p.yaw);

        float wishX = 0.0f;
        float wishZ = 0.0f;
        if (input.forward) { wishX += fwdX; wishZ += fwdZ; }
        if (input.backward) { wishX -= fwdX; wishZ -= fwdZ; }
        if (input.right) { wishX += rightX; wishZ += rightZ; }
        if (input.left) { wishX -= rightX; wishZ -= rightZ; }
        const float len = std::sqrt(wishX * wishX + wishZ * wishZ);
        if (len > 0.001f) {
            wishX /= len;
            wishZ /= len;
            if (input.sprint && !p.parachuting) {
                wishX *= 1.32f;
                wishZ *= 1.32f;
            }
            m_bobTime += dt * 9.0f;
        }

        if (p.parachuting && input.gliderTogglePressed) {
            p.parachuting = false;
        } else if (!p.parachuting && input.jumpPressed) {
            if (p.grounded) {
                p.vy = 8.4f;
                p.grounded = false;
            } else if (p.y > EvaluateIslandHeight(p.x, p.z, m_layout.seed) + 2.8f) {
                p.parachuting = true;
            }
        }

        MoveCombatant(p, wishX, wishZ, dt);

        // Nearby loot check & auto/manual collection
        m_nearLootLabel.clear();
        for (auto& lp : m_pickups) {
            if (lp.collected) continue;
            const float dx = lp.x - p.x;
            const float dz = lp.z - p.z;
            const float d2 = dx * dx + dz * dz;
            if (d2 < 3.0f * 3.0f && std::abs(lp.y - p.y) < 3.2f) {
                m_nearLootLabel = LootDisplayName(lp.type);
                if (d2 < 1.85f * 1.85f || input.lootPressed) {
                    lp.collected = true;
                    ApplyLootToActor(p, lp.type);
                    ev.looted = true;
                }
            }
        }

        // Player firing along third-person crosshair vector
        if (input.fireHeld) {
            const float cp = std::cos(m_camPitch);
            const forge::math::Vec3 aimDir{
                std::sin(p.yaw) * cp, std::sin(m_camPitch) + 0.03f, -std::cos(p.yaw) * cp};
            TryFireWeapon(p, aimDir, ev);
        }
    }

    UpdateBots(dt, ev);
    UpdateProjectiles(dt, ev);
    UpdateStorm(dt, ev);
    SyncNetworking(dt, input);
    forge::gameplay::ParticleSystem::Update(dt, m_registry, nullptr);

    // Sync ECS component transforms
    for (auto& a : m_actors) {
        if (a.meshEntity != forge::ecs::kNullEntity && m_registry.Valid(a.meshEntity)) {
            auto& tr = m_registry.Get<forge::math::Transform>(a.meshEntity);
            tr.position = {a.x, a.y, a.z};
            tr.rotation = glm::angleAxis(-a.yaw, forge::math::Vec3(0.0f, 1.0f, 0.0f));
            tr.scale = a.alive ? forge::math::Vec3{1.0f, 1.0f, 1.0f}
                               : forge::math::Vec3{0.0f, 0.0f, 0.0f};
        }
        if (a.gliderEntity != forge::ecs::kNullEntity && m_registry.Valid(a.gliderEntity)) {
            auto& gtr = m_registry.Get<forge::math::Transform>(a.gliderEntity);
            gtr.position = {a.x, a.y, a.z};
            gtr.rotation = glm::angleAxis(-a.yaw, forge::math::Vec3(0.0f, 1.0f, 0.0f));
            gtr.scale = (a.alive && a.parachuting) ? forge::math::Vec3{1.0f, 1.0f, 1.0f}
                                                   : forge::math::Vec3{0.0f, 0.0f, 0.0f};
        }
    }

    for (std::size_t i = 0ULL; i < m_pickups.size(); ++i) {
        auto& lp = m_pickups[i];
        if (lp.entity != forge::ecs::kNullEntity && m_registry.Valid(lp.entity)) {
            auto& tr = m_registry.Get<forge::math::Transform>(lp.entity);
            tr.position = {lp.x, lp.y + std::sin(m_matchTime * 3.0f + static_cast<float>(i)) * 0.14f, lp.z};
            tr.rotation =
                glm::angleAxis(m_matchTime * 1.9f + static_cast<float>(i),
                               forge::math::Vec3(0.0f, 1.0f, 0.0f));
            tr.scale = lp.collected ? forge::math::Vec3{0.0f, 0.0f, 0.0f}
                                    : forge::math::Vec3{1.0f, 1.0f, 1.0f};
        }
    }

    for (const auto& tb : m_tracers) {
        if (tb.entity != forge::ecs::kNullEntity && m_registry.Valid(tb.entity)) {
            auto& tr = m_registry.Get<forge::math::Transform>(tb.entity);
            if (tb.active) {
                tr.position = {tb.x, tb.y, tb.z};
                tr.scale = {0.42f, 0.42f, 2.2f};
                const forge::math::Vec3 d =
                    glm::normalize(forge::math::Vec3(tb.vx, tb.vy, tb.vz));
                tr.rotation = glm::quatLookAt(d, forge::math::Vec3(0.0f, 1.0f, 0.0f));
            } else {
                tr.position = {0.0f, -100.0f, 0.0f};
                tr.scale = {0.0f, 0.0f, 0.0f};
            }
        }
    }

    if (m_stormEntity != forge::ecs::kNullEntity && m_registry.Valid(m_stormEntity)) {
        auto& str = m_registry.Get<forge::math::Transform>(m_stormEntity);
        str.position = {m_storm.centerX, 0.0f, m_storm.centerZ};
        str.scale = {m_storm.currentRadius, 1.0f, m_storm.currentRadius};
    }

    return ev;
}

int ApexWorld::AliveCount() const {
    int count = 0;
    for (const auto& a : m_actors) {
        if (a.alive) ++count;
    }
    return count;
}

bool ApexWorld::InStormWarning() const {
    if (m_actors.empty()) return false;
    const auto& p = m_actors[0];
    const float dx = p.x - m_storm.centerX;
    const float dz = p.z - m_storm.centerZ;
    return std::sqrt(dx * dx + dz * dz) > m_storm.currentRadius;
}

void ApexWorld::SetPlayerGroundedForTest(float x, float z) {
    auto& p = m_actors[0];
    p.x = x;
    p.z = z;
    p.y = EvaluateIslandHeight(x, z, m_layout.seed);
    p.vy = 0.0f;
    p.grounded = true;
    p.parachuting = false;
}

void ApexWorld::ShrinkStormForTest(float newRadius) {
    m_storm.currentRadius = newRadius;
    m_storm.targetRadius = newRadius;
}

forge::render::RenderCamera ApexWorld::BuildCamera(float aspectRatio) const {
    forge::render::RenderCamera cam;
    const auto& p = m_actors[0];
    const forge::math::Vec3 fwd{std::sin(p.yaw) * std::cos(m_camPitch),
                                std::sin(m_camPitch),
                                -std::cos(p.yaw) * std::cos(m_camPitch)};
    const forge::math::Vec3 right{std::cos(p.yaw), 0.0f, std::sin(p.yaw)};

    const float dist = p.parachuting ? 7.8f : 4.9f;
    const float camUp = p.parachuting ? 2.8f : 1.75f;
    const forge::math::Vec3 target{p.x + right.x * 0.45f, p.y + kEyeHeight, p.z + right.z * 0.45f};
    forge::math::Vec3 pos = target - fwd * dist + forge::math::Vec3(0.0f, camUp * 0.35f, 0.0f);
    const float groundBelowCam = EvaluateIslandHeight(pos.x, pos.z, m_layout.seed) + 0.75f;
    if (pos.y < groundBelowCam) {
        pos.y = groundBelowCam;
    }

    cam.position = pos;
    cam.view = glm::lookAt(pos, target + fwd * 8.0f, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    cam.proj = forge::math::PerspectiveReversedZ(glm::radians(70.0f), std::max(0.2f, aspectRatio),
                                                 0.08f, 280.0f);
    cam.nearClip = 0.08f;
    cam.farClip = 280.0f;
    return cam;
}

forge::render::RenderSettings ApexWorld::BuildRenderSettings(bool lowPowerMode) const {
    forge::render::RenderSettings s;
    s.exposure = 0.88f;
    s.bloomIntensity = lowPowerMode ? 0.0f : 0.14f;
    s.ssaoStrength = lowPowerMode ? 0.0f : 0.36f;
    s.fogDensity = 0.0022f;
    s.fogColor = {0.42f, 0.74f, 0.96f};
    s.enableShadows = true;
    s.enableSsao = !lowPowerMode;
    s.enableBloom = !lowPowerMode;
    s.enableMsaa = !lowPowerMode;
    s.enableFxaa = true;
    s.cameraFovDeg = 70.0f;
    return s;
}

} // namespace apex_drop
