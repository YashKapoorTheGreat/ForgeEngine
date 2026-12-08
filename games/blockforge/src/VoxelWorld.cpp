#include "blockforge/VoxelWorld.hpp"

#include "forge/assets/SceneSerializer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace blockforge {
namespace {

[[nodiscard]] int FloorDiv(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) {
        --q;
    }
    return q;
}

[[nodiscard]] int FloorMod(int a, int b) {
    int m = a % b;
    if (m < 0) {
        m += b;
    }
    return m;
}

[[nodiscard]] forge::math::Vec3 SkyTintForTime(float timeOfDay) {
    const float sunAngle = timeOfDay * 6.2831853f;
    const float sunSin = std::sin(sunAngle);
    const float dayWeight = std::clamp(sunSin * 1.45f + 0.25f, 0.0f, 1.0f);
    const float duskWeight =
        std::clamp(1.0f - std::abs(sunSin - 0.04f) * 4.5f, 0.0f, 1.0f);
    const forge::math::Vec3 nightSky{0.025f, 0.038f, 0.095f};
    const forge::math::Vec3 daySky{0.58f, 0.78f, 0.96f};
    const forge::math::Vec3 duskSky{0.96f, 0.46f, 0.24f};
    return glm::mix(glm::mix(nightSky, daySky, dayWeight), duskSky, duskWeight * 0.72f);
}

[[nodiscard]] bool BoxInsideFrustum(const std::array<forge::math::Vec4, 6>& planes,
                                    const forge::math::Vec3& mn,
                                    const forge::math::Vec3& mx,
                                    float margin) {
    for (const auto& p : planes) {
        const forge::math::Vec3 n{p.x, p.y, p.z};
        const forge::math::Vec3 posVertex{
            n.x >= 0.0f ? mx.x : mn.x,
            n.y >= 0.0f ? mx.y : mn.y,
            n.z >= 0.0f ? mx.z : mn.z,
        };
        if (glm::dot(n, posVertex) + p.w < -margin) {
            return false;
        }
    }
    return true;
}

} // namespace

void VoxelWorld::AttachRenderer(forge::render::Renderer* renderer) {
    m_renderer = renderer;
    if (m_renderer == nullptr) {
        return;
    }
    m_renderer->UploadMaterial("block:atlas", CreateBlockAtlasMaterial());
    m_renderer->UploadMaterial("block:cutout", CreateBlockCutoutMaterial());
    m_renderer->UploadMaterial("block:water", CreateBlockWaterMaterial());
    m_renderer->UploadMesh("block:selection", BuildSelectionBoxMesh());
    m_renderer->UploadMesh("block:mob_sheep", BuildSheepMobMesh());
    m_renderer->UploadMesh("block:mob_slime", BuildSlimeMobMesh());
    for (int b = 1; b < static_cast<int>(BlockId::Count); ++b) {
        const auto bid = static_cast<BlockId>(b);
        m_renderer->UploadMesh("block:drop_" + std::to_string(b), BuildDropItemMesh(bid));
    }
}

void VoxelWorld::Shutdown() {
    for (auto& fut : m_pendingMeshes) {
        if (fut.valid()) {
            fut.wait();
        }
    }
    m_pendingMeshes.clear();
    m_chunks.clear();
    m_mobs.clear();
    m_drops.clear();
    m_nextDropId = 1;
    m_beaconLights.clear();
    m_registry.Clear();
    m_sunEntity = forge::ecs::kNullEntity;
    m_selectionEntity = forge::ecs::kNullEntity;
    m_heldLightEntity = forge::ecs::kNullEntity;
    m_particleEntity = forge::ecs::kNullEntity;
    m_particleBatch = {};
    m_visibleChunkCount = 0;
    m_totalGreedyQuads = 0;
    m_totalCandidateFaces = 0;
    m_hasStepped = false;
}

void VoxelWorld::StartSession(BlockforgeSaveData& save, forge::core::JobSystem& jobs) {
    Shutdown();

    m_viewRadius = std::clamp(save.settings.viewDistance, 2, 5);
    m_flying = false;
    m_underwater = false;
    m_prevJumpDown = false;
    m_prevInWater = false;
    m_hurtFlash = 0.0f;
    m_breakProgress = 0.0f;
    m_breakTargetY = -999;

    // 1. Directional Sun / Moon Light Entity
    m_sunEntity = m_registry.Create();
    m_registry.Emplace<forge::assets::TagComponent>(m_sunEntity, "BlockSun");
    m_registry.Emplace<forge::math::Transform>(m_sunEntity);
    forge::assets::LightComponent sunL;
    sunL.type = forge::assets::LightType::Directional;
    sunL.intensity = 2.9f;
    sunL.castShadow = true;
    m_registry.Emplace<forge::assets::LightComponent>(m_sunEntity, sunL);

    // 2. Targeted Block Selection Wire Outline
    m_selectionEntity = m_registry.Create();
    m_registry.Emplace<forge::assets::TagComponent>(m_selectionEntity, "BlockSelection");
    auto& selTr = m_registry.Emplace<forge::math::Transform>(m_selectionEntity);
    selTr.scale = {0.0f, 0.0f, 0.0f};
    forge::assets::MeshRendererComponent selMr;
    selMr.meshPath = "block:selection";
    selMr.materialPreset = "default";
    selMr.baseColor = {1.0f, 0.96f, 0.72f, 1.0f};
    selMr.emissiveColor = {0.30f, 0.25f, 0.10f};
    selMr.castShadow = false;
    selMr.visible = false;
    m_registry.Emplace<forge::assets::MeshRendererComponent>(m_selectionEntity, selMr);

    // 3. Held Torch / Glowstone Dynamic Point Light
    m_heldLightEntity = m_registry.Create();
    m_registry.Emplace<forge::assets::TagComponent>(m_heldLightEntity, "HeldTorchLight");
    m_registry.Emplace<forge::math::Transform>(m_heldLightEntity);
    forge::assets::LightComponent torchL;
    torchL.type = forge::assets::LightType::Point;
    torchL.color = {1.0f, 0.72f, 0.34f};
    torchL.intensity = 0.0f;
    torchL.range = 11.5f;
    torchL.castShadow = false;
    m_registry.Emplace<forge::assets::LightComponent>(m_heldLightEntity, torchL);

    // 4. World Particle System Emitter (break chips, water splash, campfire sparks)
    m_particleEntity = m_registry.Create();
    m_registry.Emplace<forge::assets::TagComponent>(m_particleEntity, "BlockParticles");
    m_registry.Emplace<forge::math::Transform>(m_particleEntity);
    forge::gameplay::ParticleEmitterComponent emitter;
    forge::gameplay::ParticleSystem::ApplyPreset(emitter, forge::gameplay::ParticlePreset::Sparks);
    emitter.emitting = false;
    emitter.loop = false;
    emitter.ratePerSec = 0.0f;
    emitter.maxParticles = 600U;
    emitter.lifetimeMin = 0.22f;
    emitter.lifetimeMax = 0.55f;
    emitter.speedMin = 1.4f;
    emitter.speedMax = 4.2f;
    emitter.startSize = 0.14f;
    emitter.collideWithGround = false;
    m_registry.Emplace<forge::gameplay::ParticleEmitterComponent>(m_particleEntity, emitter);

    // 5. Generate initial (2R+1)^2 chunk grid synchronously
    const int centerCx = FloorDiv(static_cast<int>(std::floor(save.playerPos.x)), kChunkSizeX);
    const int centerCz = FloorDiv(static_cast<int>(std::floor(save.playerPos.z)), kChunkSizeZ);
    std::vector<std::int64_t> initialKeys;
    for (int dz = -m_viewRadius; dz <= m_viewRadius; ++dz) {
        for (int dx = -m_viewRadius; dx <= m_viewRadius; ++dx) {
            const int cx = centerCx + dx;
            const int cz = centerCz + dz;
            const std::int64_t key = PackChunkKey(cx, cz);
            ChunkEntry entry;
            entry.chunk.cx = cx;
            entry.chunk.cz = cz;
            GenerateChunkTerrain(entry.chunk, save.worldSeed);
            if (auto itEd = save.editedChunks.find(key);
                itEd != save.editedChunks.end() && itEd->second.size() == kChunkVolume) {
                for (std::size_t bi = 0; bi < kChunkVolume; ++bi) {
                    entry.chunk.blocks[bi] = static_cast<BlockId>(itEd->second[bi]);
                }
            }
            entry.opaqueEntity = m_registry.Create();
            entry.cutoutEntity = m_registry.Create();
            entry.waterEntity = m_registry.Create();

            auto setupChunkEntity = [&](forge::ecs::Entity ent, const std::string& tag,
                                        const std::string& meshKey, const std::string& matKey,
                                        bool castShad, float rough, float metal) {
                m_registry.Emplace<forge::assets::TagComponent>(ent, tag);
                auto& tr = m_registry.Emplace<forge::math::Transform>(ent);
                tr.position = {static_cast<float>(cx * kChunkSizeX), 0.0f,
                               static_cast<float>(cz * kChunkSizeZ)};
                forge::assets::MeshRendererComponent mr;
                mr.meshPath = meshKey;
                mr.materialPreset = matKey;
                mr.roughness = rough;
                mr.metallic = metal;
                mr.castShadow = castShad;
                mr.visible = false;
                m_registry.Emplace<forge::assets::MeshRendererComponent>(ent, mr);
            };

            const std::string suffix = std::to_string(cx) + "_" + std::to_string(cz);
            setupChunkEntity(entry.opaqueEntity, "ChunkOp_" + suffix, "bf_chunk_op_" + suffix,
                             "block:atlas", true, 0.88f, 0.0f);
            setupChunkEntity(entry.cutoutEntity, "ChunkCut_" + suffix, "bf_chunk_cut_" + suffix,
                             "block:cutout", true, 0.86f, 0.0f);
            setupChunkEntity(entry.waterEntity, "ChunkWat_" + suffix, "bf_chunk_wat_" + suffix,
                             "block:water", false, 0.12f, 0.06f);

            m_chunks.emplace(key, std::move(entry));
            initialKeys.push_back(key);
        }
    }

    // Parallel light + greedy mesh build across all initial chunks with 3x3 real neighbor lookup
    std::vector<ChunkMeshOutput> builtOutputs(initialKeys.size());
    jobs.ParallelFor(initialKeys.size(), 1U, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            const auto& entry = m_chunks.at(initialKeys[i]);
            ChunkMeshInput input;
            PrepareChunkInput(entry.chunk.cx, entry.chunk.cz, save, input);
            builtOutputs[i] = BuildChunkMeshes(input);
        }
    });
    for (std::size_t i = 0; i < initialKeys.size(); ++i) {
        auto& entry = m_chunks.at(initialKeys[i]);
        ApplyChunkMeshOutput(entry, builtOutputs[i]);
        entry.dirty = false;
    }

    // 6. Validate and finalize safe player spawn position above solid surface
    auto needsSpawnRelocate = [&]() {
        const forge::math::Vec3 footMin{save.playerPos.x - 0.30f, save.playerPos.y + 0.05f,
                                        save.playerPos.z - 0.30f};
        const forge::math::Vec3 footMax{save.playerPos.x + 0.30f, save.playerPos.y + 1.75f,
                                        save.playerPos.z + 0.30f};
        if (CollidesSolidAabb(footMin, footMax)) {
            return true;
        }
        const int px = static_cast<int>(std::floor(save.playerPos.x));
        const int py = static_cast<int>(std::floor(save.playerPos.y));
        const int pz = static_cast<int>(std::floor(save.playerPos.z));
        if (py <= 1 || py >= kChunkSizeY - 3) {
            return true;
        }
        if (GetBlock(px, py, pz) == BlockId::Water ||
            GetBlock(px, py + 1, pz) == BlockId::Water) {
            return true;
        }
        // Always require solid block directly underneath feet on load/spawn
        const bool hasSolidDirectlyUnder =
            GetBlockSpec(GetBlock(px, py - 1, pz)).solid;
        if (!hasSolidDirectlyUnder) {
            return true;
        }
        return false;
    };

    if (needsSpawnRelocate()) {
        save.playerPos = FindSafeSpawnPos(save.worldSeed);
    }

    save.health = std::clamp(save.health, 1.0f, 20.0f);
    save.hunger = std::clamp(save.hunger, 1.0f, 20.0f);

    m_flyPos = save.playerPos;
    m_flyVel = {0.0f, 0.0f, 0.0f};
    m_airPeakY = save.playerPos.y;
    m_lastStepSyncPos = save.playerPos;
    m_timestep.Reset();
    m_motor.SetPosition(save.playerPos);
    m_motor.SetVelocity({0.0f, 0.0f, 0.0f});
    m_fpCamera.Reset(save.playerPos + forge::math::Vec3{0.0f, 1.62f, 0.0f});

    // 7. Spawn passive Meadow Sheep & nocturnal Cave Slime mobs on solid grass near outpost
    const std::array<std::pair<int, int>, 6> mobOffsets = {{
        {-5, -4},
        {4, -6},
        {-7, 5},
        {8, -3},
        {13, 14},
        {-11, -10},
    }};
    for (std::size_t idx = 0; idx < mobOffsets.size(); ++idx) {
        const int mx = static_cast<int>(std::floor(save.playerPos.x)) + mobOffsets[idx].first;
        const int mz = static_cast<int>(std::floor(save.playerPos.z)) + mobOffsets[idx].second;
        int my = kWaterLevel + 1;
        for (int y = kChunkSizeY - 4; y >= 2; --y) {
            const BlockId blk = GetBlock(mx, y, mz);
            if (GetBlockSpec(blk).solid && blk != BlockId::Leaves &&
                GetBlock(mx, y + 1, mz) == BlockId::Air &&
                GetBlock(mx, y + 2, mz) == BlockId::Air) {
                my = y;
                break;
            }
        }
        if (my <= kWaterLevel && GetBlock(mx, my, mz) == BlockId::Water) {
            continue;
        }
        MobEntity mob;
        mob.id = static_cast<std::uint32_t>(idx + 1U);
        mob.kind = (idx >= 4U) ? MobKind::Slime : MobKind::Sheep;
        mob.position = {static_cast<float>(mx) + 0.5f, static_cast<float>(my) + 1.02f,
                        static_cast<float>(mz) + 0.5f};
        mob.yaw = static_cast<float>(idx) * 1.1f;
        mob.health = (mob.kind == MobKind::Sheep) ? 8.0f : 10.0f;
        mob.maxHealth = mob.health;
        mob.aiTimer = static_cast<float>(idx) * 0.7f;
        mob.entity = m_registry.Create();
        m_registry.Emplace<forge::assets::TagComponent>(
            mob.entity, mob.kind == MobKind::Sheep ? "MeadowSheep" : "CaveSlime");
        auto& tr = m_registry.Emplace<forge::math::Transform>(mob.entity);
        tr.position = mob.position;
        // Mob meshes have head/eyes pointing along local -Z; -yaw aligns -Z with (+sin(yaw), 0, -cos(yaw)).
        tr.rotation = glm::angleAxis(-mob.yaw, forge::math::Vec3{0.0f, 1.0f, 0.0f});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = (mob.kind == MobKind::Sheep) ? "block:mob_sheep" : "block:mob_slime";
        mr.materialPreset = "default";
        mr.roughness = (mob.kind == MobKind::Sheep) ? 0.85f : 0.35f;
        mr.castShadow = true;
        mr.visible = true;
        m_registry.Emplace<forge::assets::MeshRendererComponent>(mob.entity, mr);
        m_mobs.push_back(mob);
    }

    RefreshMetricsAndLights(save);
}

void VoxelWorld::SetViewRadius(int radius,
                               const BlockforgeSaveData& save,
                               forge::core::JobSystem& jobs) {
    const int clamped = std::clamp(radius, 2, 5);
    if (clamped == m_viewRadius) {
        return;
    }
    m_viewRadius = clamped;
    UpdateChunkStreaming(save, jobs);
}

void VoxelWorld::PrepareChunkInput(int cx,
                                   int cz,
                                   const BlockforgeSaveData& save,
                                   ChunkMeshInput& out) const {
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int ncx = cx + dx;
            const int ncz = cz + dz;
            const std::int64_t key = PackChunkKey(ncx, ncz);
            const auto snz = static_cast<std::size_t>(dz + 1);
            const auto snx = static_cast<std::size_t>(dx + 1);
            out.present[snz][snx] = true;
            auto& slot = out.grid[snz][snx];
            if (auto it = m_chunks.find(key); it != m_chunks.end()) {
                slot = it->second.chunk;
            } else {
                slot.cx = ncx;
                slot.cz = ncz;
                GenerateChunkTerrain(slot, save.worldSeed);
                if (auto itEd = save.editedChunks.find(key);
                    itEd != save.editedChunks.end() && itEd->second.size() == kChunkVolume) {
                    for (std::size_t bi = 0; bi < kChunkVolume; ++bi) {
                        slot.blocks[bi] = static_cast<BlockId>(itEd->second[bi]);
                    }
                }
            }
        }
    }
}

void VoxelWorld::ApplyChunkMeshOutput(ChunkEntry& entry, const ChunkMeshOutput& output) {
    entry.greedyQuads = output.greedyQuadCount;
    entry.candidateFaces = output.candidateFaceCount;
    const std::string suffix =
        std::to_string(entry.chunk.cx) + "_" + std::to_string(entry.chunk.cz);

    auto uploadOrToggle = [&](forge::ecs::Entity ent, const std::string& meshKey,
                              const forge::assets::MeshData& mesh, bool* outHasGeo) {
        if (outHasGeo != nullptr) {
            *outHasGeo = !mesh.indices.empty();
        }
        if (!m_registry.Valid(ent)) {
            return;
        }
        auto& mr = m_registry.Get<forge::assets::MeshRendererComponent>(ent);
        if (mesh.indices.empty()) {
            mr.visible = false;
        } else {
            if (m_renderer != nullptr) {
                m_renderer->UploadMesh(meshKey, mesh);
            }
            mr.visible = true;
        }
    };

    uploadOrToggle(entry.opaqueEntity, "bf_chunk_op_" + suffix, output.opaqueMesh, nullptr);
    uploadOrToggle(entry.cutoutEntity, "bf_chunk_cut_" + suffix, output.cutoutMesh,
                   &entry.hasCutoutGeo);
    uploadOrToggle(entry.waterEntity, "bf_chunk_wat_" + suffix, output.waterMesh,
                   &entry.hasWaterGeo);
}

void VoxelWorld::ScheduleChunkBuild(int cx,
                                    int cz,
                                    const BlockforgeSaveData& save,
                                    forge::core::JobSystem& jobs) {
    const std::int64_t key = PackChunkKey(cx, cz);
    auto it = m_chunks.find(key);
    if (it == m_chunks.end() || it->second.buildInFlight) {
        return;
    }
    it->second.buildInFlight = true;
    it->second.dirty = false;

    ChunkMeshInput input;
    PrepareChunkInput(cx, cz, save, input);

    m_pendingMeshes.push_back(jobs.Submit([cx, cz, in = std::move(input)]() mutable {
        PendingMeshResult res;
        res.cx = cx;
        res.cz = cz;
        res.output = BuildChunkMeshes(in);
        return res;
    }));
}

void VoxelWorld::RebuildChunkSync(int cx, int cz, const BlockforgeSaveData& save) {
    const std::int64_t key = PackChunkKey(cx, cz);
    auto it = m_chunks.find(key);
    if (it == m_chunks.end()) {
        return;
    }
    ChunkMeshInput input;
    PrepareChunkInput(cx, cz, save, input);
    const ChunkMeshOutput out = BuildChunkMeshes(input);
    ApplyChunkMeshOutput(it->second, out);
    it->second.dirty = false;
    it->second.buildInFlight = false;
}

void VoxelWorld::PollAsyncMeshes() {
    bool rebuiltAny = false;
    for (std::size_t i = 0; i < m_pendingMeshes.size();) {
        auto& fut = m_pendingMeshes[i];
        if (fut.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            PendingMeshResult res = fut.get();
            const std::int64_t key = PackChunkKey(res.cx, res.cz);
            if (auto it = m_chunks.find(key); it != m_chunks.end()) {
                it->second.buildInFlight = false;
                ApplyChunkMeshOutput(it->second, res.output);
                rebuiltAny = true;
            }
            m_pendingMeshes[i] = std::move(m_pendingMeshes.back());
            m_pendingMeshes.pop_back();
        } else {
            ++i;
        }
    }
    (void)rebuiltAny;
}

void VoxelWorld::UpdateChunkStreaming(const BlockforgeSaveData& save,
                                      forge::core::JobSystem& jobs) {
    const int centerCx = FloorDiv(static_cast<int>(std::floor(save.playerPos.x)), kChunkSizeX);
    const int centerCz = FloorDiv(static_cast<int>(std::floor(save.playerPos.z)), kChunkSizeZ);

    // 1. Prune out-of-range chunks
    for (auto it = m_chunks.begin(); it != m_chunks.end();) {
        if (std::abs(it->second.chunk.cx - centerCx) > m_viewRadius ||
            std::abs(it->second.chunk.cz - centerCz) > m_viewRadius) {
            if (!it->second.buildInFlight) {
                m_registry.Destroy(it->second.opaqueEntity);
                m_registry.Destroy(it->second.cutoutEntity);
                m_registry.Destroy(it->second.waterEntity);
                it = m_chunks.erase(it);
                continue;
            }
        }
        ++it;
    }

    // 2. Ensure chunks inside [centerCx-R..centerCx+R] exist & mark outer neighbor dirty on creation
    bool createdNew = false;
    for (int dz = -m_viewRadius; dz <= m_viewRadius; ++dz) {
        for (int dx = -m_viewRadius; dx <= m_viewRadius; ++dx) {
            const int cx = centerCx + dx;
            const int cz = centerCz + dz;
            const std::int64_t key = PackChunkKey(cx, cz);
            if (m_chunks.contains(key)) {
                continue;
            }
            ChunkEntry entry;
            entry.chunk.cx = cx;
            entry.chunk.cz = cz;
            GenerateChunkTerrain(entry.chunk, save.worldSeed);
            if (auto itEd = save.editedChunks.find(key);
                itEd != save.editedChunks.end() && itEd->second.size() == kChunkVolume) {
                for (std::size_t bi = 0; bi < kChunkVolume; ++bi) {
                    entry.chunk.blocks[bi] = static_cast<BlockId>(itEd->second[bi]);
                }
            }
            entry.opaqueEntity = m_registry.Create();
            entry.cutoutEntity = m_registry.Create();
            entry.waterEntity = m_registry.Create();

            auto setupEnt = [&](forge::ecs::Entity ent, const std::string& tag,
                                const std::string& meshKey, const std::string& matKey,
                                bool castShad, float rough, float metal) {
                m_registry.Emplace<forge::assets::TagComponent>(ent, tag);
                auto& tr = m_registry.Emplace<forge::math::Transform>(ent);
                tr.position = {static_cast<float>(cx * kChunkSizeX), 0.0f,
                               static_cast<float>(cz * kChunkSizeZ)};
                forge::assets::MeshRendererComponent mr;
                mr.meshPath = meshKey;
                mr.materialPreset = matKey;
                mr.roughness = rough;
                mr.metallic = metal;
                mr.castShadow = castShad;
                mr.visible = false;
                m_registry.Emplace<forge::assets::MeshRendererComponent>(ent, mr);
            };
            const std::string suffix = std::to_string(cx) + "_" + std::to_string(cz);
            setupEnt(entry.opaqueEntity, "ChunkOp_" + suffix, "bf_chunk_op_" + suffix,
                     "block:atlas", true, 0.88f, 0.0f);
            setupEnt(entry.cutoutEntity, "ChunkCut_" + suffix, "bf_chunk_cut_" + suffix,
                     "block:cutout", true, 0.86f, 0.0f);
            setupEnt(entry.waterEntity, "ChunkWat_" + suffix, "bf_chunk_wat_" + suffix,
                     "block:water", false, 0.12f, 0.06f);
            entry.dirty = true;
            m_chunks.emplace(key, std::move(entry));
            createdNew = true;

            // Dirty newly adjoined inner border neighbors so seams rebuild cleanly
            const int nxOffsets[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            for (const auto& off : nxOffsets) {
                const std::int64_t nKey = PackChunkKey(cx + off[0], cz + off[1]);
                if (auto nIt = m_chunks.find(nKey); nIt != m_chunks.end()) {
                    nIt->second.dirty = true;
                }
            }
        }
    }

    // 3. Schedule up to 4 dirty chunk builds per frame sorted closest-first
    std::vector<std::tuple<int, int, int>> dirtyList;
    for (const auto& [key, entry] : m_chunks) {
        (void)key;
        if (entry.dirty && !entry.buildInFlight) {
            const int d2 = (entry.chunk.cx - centerCx) * (entry.chunk.cx - centerCx) +
                           (entry.chunk.cz - centerCz) * (entry.chunk.cz - centerCz);
            dirtyList.emplace_back(d2, entry.chunk.cx, entry.chunk.cz);
        }
    }
    std::sort(dirtyList.begin(), dirtyList.end());
    const std::size_t budget = createdNew ? 6U : 4U;
    for (std::size_t i = 0; i < std::min(dirtyList.size(), budget); ++i) {
        ScheduleChunkBuild(std::get<1>(dirtyList[i]), std::get<2>(dirtyList[i]), save, jobs);
    }
}

void VoxelWorld::RefreshMetricsAndLights(const BlockforgeSaveData& save) {
    std::size_t qSum = 0;
    std::size_t cSum = 0;
    for (const auto& [k, entry] : m_chunks) {
        (void)k;
        qSum += entry.greedyQuads;
        cSum += entry.candidateFaces;
    }
    m_totalGreedyQuads = qSum;
    m_totalCandidateFaces = cSum;

    // Collect closest emissive torches/campfires/glowstones to player (up to 10 dynamic lights)
    for (const auto e : m_beaconLights) {
        m_registry.Destroy(e);
    }
    m_beaconLights.clear();

    struct LightCandidate {
        float distSq{0.0f};
        forge::math::Vec3 pos{0.0f};
        forge::math::Vec3 color{1.0f};
        float intensity{2.5f};
        float range{11.0f};
    };
    std::vector<LightCandidate> candidates;
    const int pCx = FloorDiv(static_cast<int>(std::floor(save.playerPos.x)), kChunkSizeX);
    const int pCz = FloorDiv(static_cast<int>(std::floor(save.playerPos.z)), kChunkSizeZ);
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const auto it = m_chunks.find(PackChunkKey(pCx + dx, pCz + dz));
            if (it == m_chunks.end()) {
                continue;
            }
            const auto& chunk = it->second.chunk;
            for (int ly = 1; ly < kChunkSizeY - 1; ++ly) {
                for (int lz = 0; lz < kChunkSizeZ; ++lz) {
                    for (int lx = 0; lx < kChunkSizeX; ++lx) {
                        const BlockId id = chunk.Get(lx, ly, lz);
                        if (id != BlockId::Torch && id != BlockId::Campfire &&
                            id != BlockId::Glowstone) {
                            continue;
                        }
                        const forge::math::Vec3 wp{
                            static_cast<float>(chunk.cx * kChunkSizeX + lx) + 0.5f,
                            static_cast<float>(ly) + (id == BlockId::Torch ? 0.72f : 0.55f),
                            static_cast<float>(chunk.cz * kChunkSizeZ + lz) + 0.5f,
                        };
                        const forge::math::Vec3 d = wp - save.playerPos;
                        LightCandidate lc;
                        lc.distSq = glm::dot(d, d);
                        lc.pos = wp;
                        if (id == BlockId::Campfire) {
                            lc.color = {1.0f, 0.58f, 0.22f};
                            lc.intensity = 3.6f;
                            lc.range = 14.0f;
                        } else if (id == BlockId::Glowstone) {
                            lc.color = {1.0f, 0.90f, 0.55f};
                            lc.intensity = 3.2f;
                            lc.range = 13.0f;
                        } else {
                            lc.color = {1.0f, 0.74f, 0.36f};
                            lc.intensity = 2.8f;
                            lc.range = 12.0f;
                        }
                        candidates.push_back(lc);
                    }
                }
            }
        }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const LightCandidate& a, const LightCandidate& b) {
                  return a.distSq < b.distSq;
              });
    for (std::size_t i = 0; i < std::min<std::size_t>(candidates.size(), 10U); ++i) {
        const auto& c = candidates[i];
        const auto ent = m_registry.Create();
        m_registry.Emplace<forge::assets::TagComponent>(ent, "VoxelTorchLight");
        auto& tr = m_registry.Emplace<forge::math::Transform>(ent);
        tr.position = c.pos;
        forge::assets::LightComponent l;
        l.type = forge::assets::LightType::Point;
        l.color = c.color;
        l.intensity = c.intensity;
        l.range = c.range;
        l.castShadow = false;
        m_registry.Emplace<forge::assets::LightComponent>(ent, l);
        m_beaconLights.push_back(ent);
    }
}

BlockId VoxelWorld::GetBlock(int wx, int wy, int wz) const {
    if (wy < 0 || wy >= kChunkSizeY) {
        return BlockId::Air;
    }
    const int cx = FloorDiv(wx, kChunkSizeX);
    const int cz = FloorDiv(wz, kChunkSizeZ);
    const auto it = m_chunks.find(PackChunkKey(cx, cz));
    if (it == m_chunks.end()) {
        return BlockId::Air;
    }
    return it->second.chunk.Get(FloorMod(wx, kChunkSizeX), wy, FloorMod(wz, kChunkSizeZ));
}

void VoxelWorld::SetBlock(int wx, int wy, int wz, BlockId id, BlockforgeSaveData& save) {
    if (wy <= 0 || wy >= kChunkSizeY - 1) {
        return;
    }
    const int cx = FloorDiv(wx, kChunkSizeX);
    const int cz = FloorDiv(wz, kChunkSizeZ);
    const int lx = FloorMod(wx, kChunkSizeX);
    const int lz = FloorMod(wz, kChunkSizeZ);
    const std::int64_t key = PackChunkKey(cx, cz);
    auto it = m_chunks.find(key);
    if (it == m_chunks.end()) {
        return;
    }

    it->second.chunk.Set(lx, wy, lz, id);
    it->second.chunk.modifiedByPlayer = true;
    auto& edVec = save.editedChunks[key];
    edVec.resize(kChunkVolume);
    for (std::size_t bi = 0; bi < kChunkVolume; ++bi) {
        edVec[bi] = static_cast<std::uint8_t>(it->second.chunk.blocks[bi]);
    }

    // Immediately rebuild edited chunk & any border-adjacent neighbor so zero 1-frame seam gaps occur
    RebuildChunkSync(cx, cz, save);
    if (lx <= 4) RebuildChunkSync(cx - 1, cz, save);
    if (lx >= kChunkSizeX - 5) RebuildChunkSync(cx + 1, cz, save);
    if (lz <= 4) RebuildChunkSync(cx, cz - 1, save);
    if (lz >= kChunkSizeZ - 5) RebuildChunkSync(cx, cz + 1, save);

    RefreshMetricsAndLights(save);
}

bool VoxelWorld::CollidesSolidAabb(const forge::math::Vec3& minB,
                                   const forge::math::Vec3& maxB) const {
    const int minX = static_cast<int>(std::floor(minB.x + 1e-4f));
    const int maxX = static_cast<int>(std::floor(maxB.x - 1e-4f));
    const int minY = static_cast<int>(std::floor(minB.y + 1e-4f));
    const int maxY = static_cast<int>(std::floor(maxB.y - 1e-4f));
    const int minZ = static_cast<int>(std::floor(minB.z + 1e-4f));
    const int maxZ = static_cast<int>(std::floor(maxB.z - 1e-4f));

    for (int by = minY; by <= maxY; ++by) {
        for (int bz = minZ; bz <= maxZ; ++bz) {
            for (int bx = minX; bx <= maxX; ++bx) {
                const BlockId id = GetBlock(bx, by, bz);
                const BlockSpec& spec = GetBlockSpec(id);
                if (!spec.solid) {
                    continue;
                }
                const float blockTop = static_cast<float>(by) + spec.blockHeight;
                const float blockBottom = static_cast<float>(by);
                if (maxB.y > blockBottom + 1e-4f && minB.y < blockTop - 1e-4f) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool VoxelWorld::OverlapsPlayer(int bx, int by, int bz, const forge::math::Vec3& pos) const {
    const forge::math::AABB blockBox{
        {static_cast<float>(bx), static_cast<float>(by), static_cast<float>(bz)},
        {static_cast<float>(bx) + 1.0f,
         static_cast<float>(by) + GetBlockSpec(GetBlock(bx, by, bz)).blockHeight,
         static_cast<float>(bz) + 1.0f},
    };
    const forge::math::AABB playerBox{
        {pos.x - 0.30f, pos.y + 0.02f, pos.z - 0.30f},
        {pos.x + 0.30f, pos.y + 1.78f, pos.z + 0.30f},
    };
    return blockBox.Intersects(playerBox);
}

forge::math::Vec3 VoxelWorld::FindSafeSpawnPos(std::uint32_t seed) const {
    (void)seed;
    auto evalCandidate = [&](int wx, int wz, forge::math::Vec3& outPos) -> bool {
        // Search actual highest solid floor block with unobstructed sky column above
        int surfY = -1;
        for (int y = kChunkSizeY - 8; y >= kWaterLevel + 1; --y) {
            const BlockId id = GetBlock(wx, y, wz);
            if (GetBlockSpec(id).solid && id != BlockId::Leaves && id != BlockId::WoodLog) {
                surfY = y;
                break;
            }
        }
        if (surfY <= kWaterLevel || surfY >= kChunkSizeY - 8) {
            return false;
        }
        for (int dy = 1; dy <= 5; ++dy) {
            if (GetBlock(wx, surfY + dy, wz) != BlockId::Air) {
                return false;
            }
        }
        const int card[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& c : card) {
            if (GetBlockSpec(GetBlock(wx + c[0], surfY + 2, wz + c[1])).solid) {
                return false;
            }
        }
        outPos = {static_cast<float>(wx) + 0.5f, static_cast<float>(surfY) + 1.02f,
                  static_cast<float>(wz) + 0.5f};
        return true;
    };

    forge::math::Vec3 found;
    if (evalCandidate(8, 8, found)) {
        return found;
    }
    for (int r = 1; r <= 24; ++r) {
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::abs(dx) != r && std::abs(dz) != r) {
                    continue;
                }
                if (evalCandidate(8 + dx, 8 + dz, found)) {
                    return found;
                }
            }
        }
    }

    // Fallback: guaranteed sky-top search upward at (8, 8)
    for (int y = kChunkSizeY - 4; y >= 1; --y) {
        if (GetBlockSpec(GetBlock(8, y, 8)).solid) {
            return {8.5f, static_cast<float>(y) + 1.05f, 8.5f};
        }
    }
    return {8.5f, 22.0f, 8.5f};
}

void VoxelWorld::RespawnPlayer(BlockforgeSaveData& save) {
    save.playerPos = FindSafeSpawnPos(save.worldSeed);
    save.health = 20.0f;
    save.hunger = 20.0f;
    m_flying = false;
    m_flyPos = save.playerPos;
    m_flyVel = {0.0f, 0.0f, 0.0f};
    m_airPeakY = save.playerPos.y;
    m_motor.SetPosition(save.playerPos);
    m_motor.SetVelocity({0.0f, 0.0f, 0.0f});
    m_fpCamera.Reset(save.playerPos + forge::math::Vec3{0.0f, 1.62f, 0.0f});
}

VoxelHit VoxelWorld::RaycastVoxel(const forge::math::Vec3& origin,
                                  const forge::math::Vec3& dir,
                                  float maxDist) const {
    VoxelHit out;
    const forge::math::Vec3 d = glm::normalize(dir);
    int x = static_cast<int>(std::floor(origin.x));
    int y = static_cast<int>(std::floor(origin.y));
    int z = static_cast<int>(std::floor(origin.z));

    const int stepX = d.x > 0.0f ? 1 : (d.x < 0.0f ? -1 : 0);
    const int stepY = d.y > 0.0f ? 1 : (d.y < 0.0f ? -1 : 0);
    const int stepZ = d.z > 0.0f ? 1 : (d.z < 0.0f ? -1 : 0);

    const float tDeltaX = std::abs(d.x) > 1e-6f ? std::abs(1.0f / d.x) : 1e9f;
    const float tDeltaY = std::abs(d.y) > 1e-6f ? std::abs(1.0f / d.y) : 1e9f;
    const float tDeltaZ = std::abs(d.z) > 1e-6f ? std::abs(1.0f / d.z) : 1e9f;

    float tMaxX =
        stepX > 0 ? (static_cast<float>(x + 1) - origin.x) * tDeltaX : (origin.x - static_cast<float>(x)) * tDeltaX;
    float tMaxY =
        stepY > 0 ? (static_cast<float>(y + 1) - origin.y) * tDeltaY : (origin.y - static_cast<float>(y)) * tDeltaY;
    float tMaxZ =
        stepZ > 0 ? (static_cast<float>(z + 1) - origin.z) * tDeltaZ : (origin.z - static_cast<float>(z)) * tDeltaZ;
    if (stepX == 0) tMaxX = 1e9f;
    if (stepY == 0) tMaxY = 1e9f;
    if (stepZ == 0) tMaxZ = 1e9f;

    int lastNx = 0, lastNy = 0, lastNz = 0;
    float dist = 0.0f;
    for (int iter = 0; iter < 64 && dist <= maxDist; ++iter) {
        const BlockId id = GetBlock(x, y, z);
        if (id != BlockId::Air && id != BlockId::Water) {
            out.hit = true;
            out.bx = x;
            out.by = y;
            out.bz = z;
            out.nx = lastNx;
            out.ny = lastNy;
            out.nz = lastNz;
            out.dist = dist;
            out.block = id;
            return out;
        }
        if (tMaxX < tMaxY && tMaxX < tMaxZ) {
            dist = tMaxX;
            tMaxX += tDeltaX;
            x += stepX;
            lastNx = -stepX;
            lastNy = 0;
            lastNz = 0;
        } else if (tMaxY < tMaxZ) {
            dist = tMaxY;
            tMaxY += tDeltaY;
            y += stepY;
            lastNx = 0;
            lastNy = -stepY;
            lastNz = 0;
        } else {
            dist = tMaxZ;
            tMaxZ += tDeltaZ;
            z += stepZ;
            lastNx = 0;
            lastNy = 0;
            lastNz = -stepZ;
        }
    }
    return out;
}

void VoxelWorld::EmitBurstAt(const forge::math::Vec3& worldPos,
                             BlockId blockId,
                             std::uint32_t count) {
    if (!m_registry.Valid(m_particleEntity)) {
        return;
    }
    auto& tr = m_registry.Get<forge::math::Transform>(m_particleEntity);
    tr.position = worldPos;
    auto& em = m_registry.Get<forge::gameplay::ParticleEmitterComponent>(m_particleEntity);
    const BlockSpec& spec = GetBlockSpec(blockId);
    if (em.colorGradient.size() >= 2) {
        em.colorGradient[0].color = {spec.iconColor.r, spec.iconColor.g, spec.iconColor.b, 1.0f};
        em.colorGradient.back().color = {spec.iconColor.r * 0.85f, spec.iconColor.g * 0.85f,
                                         spec.iconColor.b * 0.85f, 0.0f};
    }
    forge::gameplay::ParticleSystem::EmitBurst(em, worldPos, count);
}

void VoxelWorld::StepMobs(float dt, BlockforgeSaveData& save, BlockFrameEvents& ev) {
    const float sunAngle = save.timeOfDay * 6.2831853f;
    const bool isNight = (std::sin(sunAngle) < 0.08f);

    for (std::size_t i = 0; i < m_mobs.size();) {
        auto& mob = m_mobs[i];
        if (mob.health <= 0.0f) {
            EmitBurstAt(mob.position + forge::math::Vec3{0.0f, 0.45f, 0.0f},
                        mob.kind == MobKind::Sheep ? BlockId::Snow : BlockId::Leaves, 18U);
            if (mob.kind == MobKind::Sheep) {
                SpawnItemDrop(BlockId::Planks, 2,
                              mob.position + forge::math::Vec3{0.0f, 0.55f, 0.0f},
                              {0.8f, 3.2f, -0.5f}, 0.35f);
                save.hunger = std::min(20.0f, save.hunger + 4.0f);
            } else {
                SpawnItemDrop(BlockId::Glowstone, 1,
                              mob.position + forge::math::Vec3{0.0f, 0.50f, 0.0f},
                              {-0.7f, 3.0f, 0.6f}, 0.35f);
            }
            ++save.mobsDefeated;
            m_registry.Destroy(mob.entity);
            m_mobs[i] = m_mobs.back();
            m_mobs.pop_back();
            continue;
        }

        mob.attackCooldown = std::max(0.0f, mob.attackCooldown - dt);
        mob.hitFlash = std::max(0.0f, mob.hitFlash - dt);
        mob.aiTimer -= dt;
        mob.hopTimer += dt;

        const forge::math::Vec3 toPlayer = save.playerPos - mob.position;
        const float dist = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);

        const auto mobForward = [](float y) -> forge::math::Vec3 {
            return {std::sin(y), 0.0f, -std::cos(y)};
        };

        forge::math::Vec3 moveDir{0.0f};
        float targetSpeed = 0.0f;
        if (mob.kind == MobKind::Slime) {
            const bool aggro = (dist < 14.0f && (isNight || dist < 7.5f));
            if (aggro && dist > 0.6f) {
                moveDir = glm::normalize(forge::math::Vec3{toPlayer.x, 0.0f, toPlayer.z});
                mob.yaw = std::atan2(moveDir.x, -moveDir.z);
                targetSpeed = 2.6f;
                if (mob.hopTimer > 1.05f &&
                    GetBlockSpec(GetBlock(static_cast<int>(std::floor(mob.position.x)),
                                          static_cast<int>(std::floor(mob.position.y - 0.12f)),
                                          static_cast<int>(std::floor(mob.position.z))))
                        .solid) {
                    mob.velocity.y = 5.4f;
                    mob.hopTimer = 0.0f;
                }
            } else {
                if (mob.aiTimer <= 0.0f) {
                    mob.aiTimer = 2.0f + static_cast<float>((mob.id * 17U) % 5U) * 0.4f;
                    mob.yaw += 1.45f;
                }
                moveDir = mobForward(mob.yaw);
                targetSpeed = 0.75f;
            }
            if (dist < 1.35f && std::abs(toPlayer.y) < 1.3f && mob.attackCooldown <= 0.0f &&
                !m_flying) {
                save.health = std::max(0.0f, save.health - 2.0f);
                mob.attackCooldown = 1.15f;
                m_hurtFlash = 0.35f;
                ev.hurt = true;
            }
        } else {
            if (mob.aiTimer <= 0.0f) {
                mob.aiTimer = 2.6f + static_cast<float>((mob.id * 29U) % 7U) * 0.35f;
                mob.yaw += (((static_cast<int>(mob.id) + static_cast<int>(mob.hopTimer)) % 2 == 0)
                                ? 0.9f
                                : -0.7f);
            }
            moveDir = mobForward(mob.yaw);
            targetSpeed = 1.15f;
        }

        // Avoid walking straight off cliffs or deep into water (look ahead in facing direction)
        const forge::math::Vec3 lookFwd = mobForward(mob.yaw);
        const int aheadX = static_cast<int>(std::floor(mob.position.x + lookFwd.x * 0.9f));
        const int aheadZ = static_cast<int>(std::floor(mob.position.z + lookFwd.z * 0.9f));
        const int curY = static_cast<int>(std::floor(mob.position.y));
        if (GetBlock(aheadX, curY - 1, aheadZ) == BlockId::Water) {
            mob.yaw += 2.2f;
            moveDir = mobForward(mob.yaw);
            targetSpeed = 0.25f;
        }

        mob.velocity.x = glm::mix(mob.velocity.x, moveDir.x * targetSpeed, std::min(1.0f, dt * 5.0f));
        mob.velocity.z = glm::mix(mob.velocity.z, moveDir.z * targetSpeed, std::min(1.0f, dt * 5.0f));
        mob.velocity.y -= 20.0f * dt;

        // Horizontal step with 1-block auto hop over pebbles
        const float nextX = mob.position.x + mob.velocity.x * dt;
        const float nextZ = mob.position.z + mob.velocity.z * dt;
        const auto mobBlockedAt = [&](float px, float py, float pz) {
            return CollidesSolidAabb({px - 0.32f, py + 0.05f, pz - 0.32f},
                                     {px + 0.32f, py + 1.05f, pz + 0.32f});
        };
        if (!mobBlockedAt(nextX, mob.position.y, nextZ)) {
            mob.position.x = nextX;
            mob.position.z = nextZ;
        } else if (!mobBlockedAt(nextX, mob.position.y + 1.05f, nextZ)) {
            mob.position.x = nextX;
            mob.position.z = nextZ;
            mob.position.y += 1.02f;
            mob.velocity.y = 0.0f;
        } else {
            mob.yaw += 1.57f;
        }

        // Vertical collision
        const float nextY = mob.position.y + mob.velocity.y * dt;
        if (mob.velocity.y <= 0.0f && mobBlockedAt(mob.position.x, nextY - 0.02f, mob.position.z)) {
            const int hitY = static_cast<int>(std::floor(nextY));
            const float blockTop = static_cast<float>(hitY) + GetBlockSpec(GetBlock(
                static_cast<int>(std::floor(mob.position.x)), hitY,
                static_cast<int>(std::floor(mob.position.z)))).blockHeight;
            if (blockTop <= mob.position.y + 0.6f) {
                mob.position.y = blockTop;
                mob.velocity.y = 0.0f;
            } else {
                mob.velocity.y = 0.0f;
            }
        } else {
            mob.position.y = std::max(1.5f, nextY);
        }

        if (m_registry.Valid(mob.entity)) {
            auto& tr = m_registry.Get<forge::math::Transform>(mob.entity);
            tr.position = mob.position;
            tr.rotation = glm::angleAxis(-mob.yaw, forge::math::Vec3{0.0f, 1.0f, 0.0f});
            auto& mr = m_registry.Get<forge::assets::MeshRendererComponent>(mob.entity);
            mr.baseColor = (mob.hitFlash > 0.01f) ? forge::math::Vec4{1.0f, 0.42f, 0.42f, 1.0f}
                                                  : forge::math::Vec4{1.0f, 1.0f, 1.0f, 1.0f};
        }
        ++i;
    }
}

BlockFrameEvents VoxelWorld::Step(float dt,
                                  const BlockInput& input,
                                  BlockforgeSaveData& save,
                                  forge::core::JobSystem& jobs) {
    BlockFrameEvents ev;
    const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
    m_hasStepped = true;
    m_hurtFlash = std::max(0.0f, m_hurtFlash - clampedDt);

    PollAsyncMeshes();
    if (std::clamp(save.settings.viewDistance, 2, 5) != m_viewRadius) {
        m_viewRadius = std::clamp(save.settings.viewDistance, 2, 5);
    }
    UpdateChunkStreaming(save, jobs);

    // 1. Hotbar selection & look integration
    if (input.selectSlot >= 0 && input.selectSlot < kHotbarSlots) {
        save.selectedSlot = input.selectSlot;
    }
    if (input.scrollDelta != 0) {
        save.selectedSlot =
            (save.selectedSlot - input.scrollDelta % kHotbarSlots + kHotbarSlots) % kHotbarSlots;
    }

    save.yaw += input.lookDeltaX;
    save.pitch = std::clamp(save.pitch + input.lookDeltaY, -1.48f, 1.48f);

    if (input.flyTogglePressed) {
        m_flying = !m_flying;
        if (m_flying) {
            m_flyPos = m_motor.Position();
            m_flyVel = {0.0f, 0.0f, 0.0f};
        } else {
            m_motor.SetPosition(m_flyPos);
            m_motor.SetVelocity({0.0f, 0.0f, 0.0f});
            m_airPeakY = m_flyPos.y;
        }
    }

    // Check if externally modified before stepping (e.g. teleported by script)
    if (glm::length(save.playerPos - m_lastStepSyncPos) > 0.05f) {
        m_motor.SetPosition(save.playerPos);
        m_flyPos = save.playerPos;
        m_airPeakY = save.playerPos.y;
    }

    // Compute move wish vector (x=right, y=forward)
    forge::math::Vec2 wish = input.analogMove;
    if (glm::length(wish) < 0.05f) {
        if (input.right) wish.x += 1.0f;
        if (input.left) wish.x -= 1.0f;
        if (input.forward) wish.y += 1.0f;
        if (input.backward) wish.y -= 1.0f;
        if (glm::length(wish) > 1.0f) {
            wish = glm::normalize(wish);
        }
    }

    const bool jumpPressed = input.jumpPressed || (input.jump && !m_prevJumpDown);
    const bool jumpHeld = input.jump;
    m_prevJumpDown = input.jump;

    // 2. Check swimming state
    const forge::math::Vec3 curPos = m_flying ? m_flyPos : m_motor.Position();
    const BlockId torsoBlock = GetBlock(static_cast<int>(std::floor(curPos.x)),
                                        static_cast<int>(std::floor(curPos.y + 0.45f)),
                                        static_cast<int>(std::floor(curPos.z)));
    const BlockId eyeBlock = GetBlock(static_cast<int>(std::floor(curPos.x)),
                                      static_cast<int>(std::floor(curPos.y + 1.55f)),
                                      static_cast<int>(std::floor(curPos.z)));
    const bool inWater = (torsoBlock == BlockId::Water);
    m_underwater = (eyeBlock == BlockId::Water);
    if (inWater && !m_prevInWater) {
        EmitBurstAt(curPos + forge::math::Vec3{0.0f, 0.5f, 0.0f}, BlockId::Water, 14U);
    }
    m_prevInWater = inWater;

    // 3. Fixed-timestep CharacterMotor movement (or creative flight)
    const forge::math::Vec3 fwdFlat =
        glm::normalize(forge::math::Vec3{std::sin(save.yaw), 0.0f, -std::cos(save.yaw)});
    const forge::math::Vec3 rightFlat =
        glm::normalize(forge::math::Vec3{std::cos(save.yaw), 0.0f, std::sin(save.yaw)});

    float planarSpeed = 0.0f;
    if (m_flying) {
        const forge::math::Vec3 wishDir = rightFlat * wish.x + fwdFlat * wish.y;
        const float flySpeed = input.sprint ? 16.0f : 9.5f;
        forge::math::Vec3 targetVel = wishDir * flySpeed;
        if (input.jump) targetVel.y += flySpeed * 0.72f;
        if (input.descend) targetVel.y -= flySpeed * 0.72f;
        m_flyVel = glm::mix(m_flyVel, targetVel, std::clamp(clampedDt * 10.0f, 0.0f, 1.0f));
        m_flyPos += m_flyVel * clampedDt;
        m_flyPos.y = std::clamp(m_flyPos.y, 1.5f, static_cast<float>(kChunkSizeY) - 2.0f);
        save.playerPos = m_flyPos;
        m_motor.SetPosition(m_flyPos);
        planarSpeed = std::sqrt(m_flyVel.x * m_flyVel.x + m_flyVel.z * m_flyVel.z);
    } else {
        forge::gameplay::CharacterMotorConfig mcfg;
        mcfg.walkSpeed = inWater ? 3.2f : 5.4f;
        mcfg.sprintSpeed = inWater ? 4.4f : 7.8f;
        mcfg.gravity = inWater ? 6.5f : 25.0f;
        mcfg.jumpVelocity = inWater ? 4.6f : 8.6f;
        mcfg.maxFallSpeed = inWater ? 4.2f : 34.0f;
        mcfg.stepHeight = 0.55f;
        mcfg.radius = 0.30f;
        mcfg.height = 1.76f;
        mcfg.variableJumpCut = !inWater;

        forge::gameplay::CharacterWorldQuery wq;
        wq.isSolidAabb = [this](const forge::math::Vec3& mn, const forge::math::Vec3& mx) {
            return CollidesSolidAabb(mn, mx);
        };

        forge::gameplay::CharacterMotorInput minp;
        minp.moveWish = wish;
        minp.yawRad = save.yaw;
        minp.sprint = input.sprint;
        minp.jumpPressed = jumpPressed;
        minp.jumpHeld = jumpHeld;

        bool anyJumped = false;
        bool anyLanded = false;
        const float fixedStep = m_timestep.fixedDt;
        if (std::abs(clampedDt - fixedStep) < 1e-4f) {
            const auto sr = m_motor.Step(fixedStep, minp, mcfg, wq);
            anyJumped = sr.jumped;
            anyLanded = sr.landed;
            planarSpeed = sr.planarSpeed;
        } else {
            m_timestep.Advance(clampedDt, [&](float fdt) {
                if (inWater && jumpHeld) {
                    auto v = m_motor.Velocity();
                    v.y = std::min(4.2f, v.y + 18.0f * fdt);
                    m_motor.SetVelocity(v);
                }
                const auto sr = m_motor.Step(fdt, minp, mcfg, wq);
                minp.jumpPressed = false; // Consume edge trigger on first substep
                if (sr.jumped) anyJumped = true;
                if (sr.landed) anyLanded = true;
                planarSpeed = sr.planarSpeed;
            });
        }
        if (anyJumped) {
            ev.jumped = true;
        }
        save.playerPos = m_motor.Position();
        if (m_motor.IsGrounded() || inWater) {
            if (anyLanded && !inWater) {
                const float drop = m_airPeakY - save.playerPos.y;
                if (drop > 4.2f) {
                    const float dmg = (drop - 3.6f) * 1.6f;
                    save.health = std::max(0.0f, save.health - dmg);
                    m_hurtFlash = 0.38f;
                    ev.hurt = true;
                }
            }
            m_airPeakY = save.playerPos.y;
        } else {
            m_airPeakY = std::max(m_airPeakY, save.playerPos.y);
        }

        if (m_motor.IsGrounded() && planarSpeed > 0.8f) {
            m_stepAccum += clampedDt * planarSpeed * 0.48f;
            if (m_stepAccum >= 1.0f) {
                m_stepAccum -= 1.0f;
                ev.stepped = true;
            }
        }
    }

    // Hunger & regeneration loop
    m_hungerDrainTimer += clampedDt;
    const float hungerRate = (input.sprint && planarSpeed > 1.0f) ? 0.06f : 0.01f;
    save.hunger = std::max(0.0f, save.hunger - hungerRate * clampedDt);
    if (save.hunger >= 14.0f && save.health < 20.0f) {
        save.health = std::min(20.0f, save.health + 0.5f * clampedDt);
    }
    if (save.health <= 0.0f) {
        RespawnPlayer(save);
        ev.hurt = true;
    }
    m_lastStepSyncPos = save.playerPos;

    // 4. Interpolated FirstPersonCamera Update
    const forge::math::Vec3 renderPos =
        m_flying ? m_flyPos : m_motor.RenderPosition(m_timestep.Alpha());
    forge::gameplay::FirstPersonCameraConfig camCfg;
    camCfg.eyeHeight = 1.62f;
    camCfg.baseFovDeg = std::clamp(save.controlSettings.fovDegrees, 55.0f, 110.0f);
    camCfg.sprintFovBoostDeg = 4.5f;
    camCfg.headBobEnabled = save.controlSettings.headBobEnabled && !m_flying;
    camCfg.nearClip = 0.08f;
    camCfg.farClip = static_cast<float>(m_viewRadius * kChunkSizeX + 64);
    m_fpCamera.Update(clampedDt, renderPos, save.yaw, save.pitch, planarSpeed,
                      m_motor.IsGrounded(), input.sprint, false, camCfg);

    // 5. Day/night sky & directional lighting update (0=sunrise, 0.25=noon, 0.50=sunset, 0.75=midnight)
    save.timeOfDay = std::fmod(save.timeOfDay + clampedDt * 0.0022f, 1.0f);
    const float sunAngle = save.timeOfDay * 6.2831853f;
    const float sunSin = std::sin(sunAngle);
    const float sunCos = std::cos(sunAngle);
    const forge::math::Vec3 lightFrom{sunCos, sunSin, 0.36f};
    const forge::math::Vec3 sunDir = -glm::normalize(lightFrom);
    if (m_registry.Valid(m_sunEntity)) {
        auto& sunTr = m_registry.Get<forge::math::Transform>(m_sunEntity);
        sunTr.rotation = glm::quatLookAt(sunDir, {0.0f, 1.0f, 0.0f});
        auto& sunL = m_registry.Get<forge::assets::LightComponent>(m_sunEntity);
        if (sunSin >= -0.05f) {
            const float dusk = std::clamp(1.0f - std::max(0.0f, sunSin) * 3.2f, 0.0f, 1.0f);
            sunL.color = glm::mix(forge::math::Vec3{1.0f, 0.97f, 0.90f},
                                  forge::math::Vec3{1.0f, 0.50f, 0.22f}, dusk);
            sunL.intensity = glm::mix(1.35f, 3.0f, std::clamp(sunSin * 1.8f, 0.0f, 1.0f));
        } else {
            sunL.color = {0.38f, 0.50f, 0.85f};
            sunL.intensity = 0.0f;
        }
    }

    // Held torch / glowstone dynamic illumination
    if (m_registry.Valid(m_heldLightEntity)) {
        const BlockId held = save.HotbarBlock(save.selectedSlot);
        const bool glows = (held == BlockId::Torch || held == BlockId::Glowstone ||
                            held == BlockId::Campfire);
        auto& tr = m_registry.Get<forge::math::Transform>(m_heldLightEntity);
        const forge::math::Vec3 eye = renderPos + forge::math::Vec3{0.0f, 1.62f, 0.0f};
        const forge::math::Vec3 viewDir = glm::normalize(forge::math::Vec3{
            std::sin(save.yaw) * std::cos(save.pitch), std::sin(save.pitch),
            -std::cos(save.yaw) * std::cos(save.pitch)});
        tr.position = eye + viewDir * 0.45f;
        auto& hl = m_registry.Get<forge::assets::LightComponent>(m_heldLightEntity);
        hl.intensity = glows ? 2.5f : 0.0f;
        hl.color = (held == BlockId::Glowstone) ? forge::math::Vec3{1.0f, 0.92f, 0.60f}
                                                : forge::math::Vec3{1.0f, 0.72f, 0.36f};
    }

    // 6. Raycast target block + combat vs mobs + hold-to-break / place
    const forge::math::Vec3 eyePos = renderPos + forge::math::Vec3{0.0f, 1.62f, 0.0f};
    const forge::math::Vec3 viewDir = glm::normalize(forge::math::Vec3{
        std::sin(save.yaw) * std::cos(save.pitch),
        std::sin(save.pitch),
        -std::cos(save.yaw) * std::cos(save.pitch),
    });

    m_lastHit = RaycastVoxel(eyePos, viewDir, 5.5f);
    if (m_registry.Valid(m_selectionEntity)) {
        auto& selTr = m_registry.Get<forge::math::Transform>(m_selectionEntity);
        auto& selMr = m_registry.Get<forge::assets::MeshRendererComponent>(m_selectionEntity);
        if (m_lastHit.hit) {
            const float bh = GetBlockSpec(m_lastHit.block).blockHeight;
            selTr.position = {static_cast<float>(m_lastHit.bx) + 0.5f,
                              static_cast<float>(m_lastHit.by) + bh * 0.5f,
                              static_cast<float>(m_lastHit.bz) + 0.5f};
            selTr.scale = {1.012f, bh + 0.012f, 1.012f};
            selMr.visible = true;
            selMr.baseColor =
                (m_breakProgress > 0.02f)
                    ? forge::math::Vec4{1.0f, 1.0f - m_breakProgress * 0.65f, 0.2f, 1.0f}
                    : forge::math::Vec4{1.0f, 0.98f, 0.85f, 1.0f};
        } else {
            selTr.scale = {0.0f, 0.0f, 0.0f};
            selMr.visible = false;
        }
    }

    // Check melee mob swing on click
    bool hitMob = false;
    if (input.breakPressed) {
        const forge::math::Ray ray{eyePos, viewDir};
        float bestDist = m_lastHit.hit ? m_lastHit.dist : 4.2f;
        MobEntity* hitMobPtr = nullptr;
        for (auto& mob : m_mobs) {
            const forge::math::AABB mobBox{
                mob.position - forge::math::Vec3{0.42f, 0.0f, 0.42f},
                mob.position + forge::math::Vec3{0.42f, 1.1f, 0.42f},
            };
            if (auto t = forge::math::IntersectRayAABB(ray, mobBox);
                t.has_value() && *t <= 3.8f && *t < bestDist) {
                bestDist = *t;
                hitMobPtr = &mob;
            }
        }
        if (hitMobPtr != nullptr) {
            hitMob = true;
            const float dmg = 3.5f + static_cast<float>(save.pickaxeTier) * 1.5f;
            hitMobPtr->health -= dmg;
            hitMobPtr->hitFlash = 0.25f;
            const forge::math::Vec3 pushDir =
                glm::normalize(forge::math::Vec3{viewDir.x, 0.0f, viewDir.z} +
                               forge::math::Vec3{1e-4f});
            hitMobPtr->velocity += pushDir * 4.5f;
            hitMobPtr->velocity.y = 3.2f;
            EmitBurstAt(hitMobPtr->position + forge::math::Vec3{0.0f, 0.5f, 0.0f},
                        hitMobPtr->kind == MobKind::Sheep ? BlockId::Snow : BlockId::Leaves, 12U);
            ev.mobHit = true;
        }
    }

    // Block breaking (supports both instant single-tap foliage, partial tap chip, and smooth hold mining)
    if (!hitMob && m_lastHit.hit && (input.breakPressed || input.breakHeld) &&
        m_lastHit.block != BlockId::Bedrock) {
        if (m_lastHit.bx != m_breakTargetX || m_lastHit.by != m_breakTargetY ||
            m_lastHit.bz != m_breakTargetZ) {
            m_breakTargetX = m_lastHit.bx;
            m_breakTargetY = m_lastHit.by;
            m_breakTargetZ = m_lastHit.bz;
            m_breakProgress = 0.0f;
        }
        const BlockSpec& spec = GetBlockSpec(m_lastHit.block);
        static constexpr std::array<float, 5> kTierSpeeds = {0.60f, 1.0f, 1.45f, 1.95f, 2.65f};
        const float tierMul =
            kTierSpeeds[static_cast<std::size_t>(std::clamp(save.pickaxeTier, 0, 4))];
        const float effectiveTime = std::max(0.08f, spec.hardnessSec / tierMul);
        if (input.breakPressed) {
            m_breakProgress += (spec.hardnessSec <= 0.20f) ? 1.05f : 0.42f;
        }
        if (input.breakHeld) {
            m_breakProgress += clampedDt / effectiveTime;
            m_chipEmitTimer += clampedDt;
            if (m_chipEmitTimer > 0.14f) {
                m_chipEmitTimer = 0.0f;
                EmitBurstAt({static_cast<float>(m_lastHit.bx) + 0.5f,
                             static_cast<float>(m_lastHit.by) + 0.5f,
                             static_cast<float>(m_lastHit.bz) + 0.5f},
                            m_lastHit.block, 4U);
            }
        }
        if (m_breakProgress >= 1.0f) {
            const BlockId broken = m_lastHit.block;
            const BlockId drop = (broken == BlockId::Stone) ? BlockId::Cobble : broken;
            const forge::math::Vec3 dropPos{static_cast<float>(m_lastHit.bx) + 0.5f,
                                            static_cast<float>(m_lastHit.by) + 0.35f,
                                            static_cast<float>(m_lastHit.bz) + 0.5f};
            SetBlock(m_lastHit.bx, m_lastHit.by, m_lastHit.bz, BlockId::Air, save);
            if (drop != BlockId::Air && drop != BlockId::Bedrock && drop != BlockId::Water) {
                const float scatterX =
                    static_cast<float>(((m_lastHit.bx * 73 ^ m_lastHit.bz * 37) & 7) - 3) * 0.25f;
                const float scatterZ =
                    static_cast<float>(((m_lastHit.bz * 53 ^ m_lastHit.by * 19) & 7) - 3) * 0.25f;
                SpawnItemDrop(drop, 1, dropPos, {scatterX, 3.2f, scatterZ}, 0.28f);
            }
            if (save.pickaxeTier > 0 && save.toolDurability > 0 && spec.hardnessSec >= 0.20f) {
                --save.toolDurability;
                if (save.toolDurability <= 0) {
                    save.pickaxeTier = 0;
                    save.toolMaxDurability = 0;
                }
            }
            EmitBurstAt({static_cast<float>(m_lastHit.bx) + 0.5f,
                         static_cast<float>(m_lastHit.by) + 0.5f,
                         static_cast<float>(m_lastHit.bz) + 0.5f},
                        broken, 16U);
            ev.blockBroken = true;
            ev.affectedBlock = broken;
            m_breakProgress = 0.0f;
            m_breakTargetY = -999;
        }
    } else {
        m_breakProgress = std::max(0.0f, m_breakProgress - clampedDt * 2.5f);
    }

    if (input.placePressed && m_lastHit.hit) {
        if (m_lastHit.block == BlockId::CraftingTable && !input.descend) {
            ev.openCraftingTable = true;
        } else {
            const BlockId placeId = save.HotbarBlock(save.selectedSlot);
            if (placeId != BlockId::Air && placeId != BlockId::Stick &&
                save.HotbarCount(save.selectedSlot) > 0) {
                const int px = m_lastHit.bx + m_lastHit.nx;
                const int py = m_lastHit.by + m_lastHit.ny;
                const int pz = m_lastHit.bz + m_lastHit.nz;
                const bool allowOverlap = !GetBlockSpec(placeId).solid;
                if ((allowOverlap || !OverlapsPlayer(px, py, pz, save.playerPos)) &&
                    GetBlock(px, py, pz) == BlockId::Air && py > 0 && py < kChunkSizeY - 1) {
                    SetBlock(px, py, pz, placeId, save);
                    save.ConsumeSlot(save.selectedSlot, 1);
                    ev.blockPlaced = true;
                    ev.affectedBlock = placeId;
                }
            }
        }
    }

    if (input.dropPressed) {
        const BlockId ejectId = save.HotbarBlock(save.selectedSlot);
        const int avail = save.HotbarCount(save.selectedSlot);
        if (ejectId != BlockId::Air && avail > 0) {
            const int dropCount = save.ConsumeSlot(save.selectedSlot, input.dropStack ? avail : 1);
            if (dropCount > 0) {
                const forge::math::Vec3 spawnPos =
                    eyePos - forge::math::Vec3{0.0f, 0.18f, 0.0f} + viewDir * 0.55f;
                const forge::math::Vec3 tossVel =
                    viewDir * 6.8f + forge::math::Vec3{0.0f, 2.2f, 0.0f};
                SpawnItemDrop(ejectId, dropCount, spawnPos, tossVel, 1.15f);
                ev.itemDropped = true;
                ev.affectedBlock = ejectId;
            }
        }
    }

    // 7. Mob AI, Dropped Items & Particle simulation
    StepMobs(clampedDt, save, ev);
    StepDrops(clampedDt, save, ev);

    // Subtle ember particles around nearby outpost campfire (12, cy+1, 11)
    m_campfireEmitTimer += clampedDt;
    if (m_campfireEmitTimer >= 0.25f) {
        m_campfireEmitTimer = 0.0f;
        const int cy = EvaluateSurfaceHeight(12, 11, save.worldSeed);
        if (GetBlock(12, cy + 1, 11) == BlockId::Campfire) {
            EmitBurstAt({12.5f, static_cast<float>(cy + 1) + 0.52f, 11.5f},
                        BlockId::Campfire, 2U);
        }
    }

    forge::gameplay::ParticleSystem::Update(clampedDt, m_registry, &jobs);
    const auto cam = BuildCamera(save, 16.0f / 9.0f);
    forge::gameplay::ParticleSystem::BuildRenderBatch(m_registry, cam.position, m_particleBatch);
    UpdateFrustumCulling(cam);

    return ev;
}

void VoxelWorld::UpdateFrustumCulling(const forge::render::RenderCamera& camera) {
    const forge::math::Mat4 vp = camera.proj * camera.view;
    auto extractRow = [&](int r) {
        return forge::math::Vec4{vp[0][r], vp[1][r], vp[2][r], vp[3][r]};
    };
    const forge::math::Vec4 r0 = extractRow(0);
    const forge::math::Vec4 r1 = extractRow(1);
    const forge::math::Vec4 r2 = extractRow(2);
    const forge::math::Vec4 r3 = extractRow(3);

    // Vulkan Reversed-Z [0..1] frustum planes (far: z>=0, near: w-z>=0)
    std::array<forge::math::Vec4, 6> planes = {{
        r3 + r0, // Left
        r3 - r0, // Right
        r3 + r1, // Top/Bottom
        r3 - r1, // Bottom/Top
        r2,      // Far (z >= 0)
        r3 - r2, // Near (w - z >= 0)
    }};
    for (auto& p : planes) {
        const float len = glm::length(forge::math::Vec3{p.x, p.y, p.z});
        if (len > 1e-6f) {
            p /= len;
        }
    }

    const int camCx = FloorDiv(static_cast<int>(std::floor(camera.position.x)), kChunkSizeX);
    const int camCz = FloorDiv(static_cast<int>(std::floor(camera.position.z)), kChunkSizeZ);
    std::size_t visCount = 0;

    for (auto& [key, entry] : m_chunks) {
        (void)key;
        const forge::math::Vec3 mn{static_cast<float>(entry.chunk.cx * kChunkSizeX), 0.0f,
                                   static_cast<float>(entry.chunk.cz * kChunkSizeZ)};
        const forge::math::Vec3 mx{mn.x + static_cast<float>(kChunkSizeX),
                                   static_cast<float>(kChunkSizeY),
                                   mn.z + static_cast<float>(kChunkSizeZ)};
        const bool alwaysKeep = (std::abs(entry.chunk.cx - camCx) <= 1 &&
                                 std::abs(entry.chunk.cz - camCz) <= 1);
        const bool inside = alwaysKeep || BoxInsideFrustum(planes, mn, mx, 6.0f);
        if (inside) {
            ++visCount;
        }
        auto applyVis = [&](forge::ecs::Entity ent, bool hasGeo) {
            if (!m_registry.Valid(ent)) {
                return;
            }
            m_registry.Get<forge::assets::MeshRendererComponent>(ent).visible = (inside && hasGeo);
        };
        applyVis(entry.opaqueEntity, true);
        applyVis(entry.cutoutEntity, entry.hasCutoutGeo);
        applyVis(entry.waterEntity, entry.hasWaterGeo);
    }
    m_visibleChunkCount = visCount;
}

forge::render::RenderCamera VoxelWorld::BuildCamera(const BlockforgeSaveData& save,
                                                    float aspectRatio) const {
    if (m_hasStepped && glm::length(save.playerPos - m_lastStepSyncPos) <= 0.05f) {
        return m_fpCamera.BuildRenderCamera(aspectRatio);
    }

    forge::render::RenderCamera cam;
    const forge::math::Vec3 eye = save.playerPos + forge::math::Vec3{0.0f, 1.62f, 0.0f};
    const forge::math::Vec3 forward = glm::normalize(forge::math::Vec3{
        std::sin(save.yaw) * std::cos(save.pitch),
        std::sin(save.pitch),
        -std::cos(save.yaw) * std::cos(save.pitch),
    });
    cam.position = eye;
    cam.view = glm::lookAt(eye, eye + forward, {0.0f, 1.0f, 0.0f});
    cam.nearClip = 0.08f;
    cam.farClip = static_cast<float>(m_viewRadius * kChunkSizeX + 64);
    const float fov = std::clamp(save.controlSettings.fovDegrees, 55.0f, 110.0f);
    cam.proj = forge::math::PerspectiveReversedZ(forge::math::Radians(fov), aspectRatio,
                                                 cam.nearClip, cam.farClip);
    return cam;
}

forge::render::RenderSettings VoxelWorld::BuildRenderSettings(const BlockforgeSaveData& save,
                                                              bool lowPowerMode,
                                                              float timeOfDay) const {
    forge::render::RenderSettings s;
    save.controlSettings.ApplyToRenderSettings(s, lowPowerMode);
    if (lowPowerMode) {
        s.enableSsao = false;
        s.enableBloom = false;
    } else {
        s.enableBloom = true;
    }
    if (m_underwater) {
        s.fogColor = {0.06f, 0.28f, 0.44f};
        s.fogDensity = 0.095f;
    } else {
        s.fogColor = SkyTintForTime(timeOfDay);
        s.fogDensity = 0.0115f;
    }
    s.exposure = 1.10f;
    s.bloomIntensity = 0.16f;
    s.debugChunkSize = static_cast<float>(kChunkSizeX);
    return s;
}

void VoxelWorld::SpawnItemDrop(BlockId block,
                               int count,
                               const forge::math::Vec3& worldPos,
                               const forge::math::Vec3& initVel,
                               float pickupDelaySec) {
    if (block == BlockId::Air || block == BlockId::Bedrock || count <= 0) {
        return;
    }
    const std::size_t idx = static_cast<std::size_t>(block);
    if (idx >= static_cast<std::size_t>(BlockId::Count)) {
        return;
    }

    // Cap total dropped item entities cleanly so headless/heavy stress runs stay fast
    if (m_drops.size() >= 96U) {
        if (m_registry.Valid(m_drops.front().entity)) {
            m_registry.Destroy(m_drops.front().entity);
        }
        m_drops.erase(m_drops.begin());
    }

    DroppedItem item;
    item.id = m_nextDropId++;
    item.block = block;
    item.count = count;
    item.position = worldPos;
    item.velocity = initVel;
    item.pickupDelaySec = std::max(0.0f, pickupDelaySec);
    item.spinYaw = static_cast<float>(item.id) * 0.85f;
    item.entity = m_registry.Create();
    m_registry.Emplace<forge::assets::TagComponent>(item.entity, "Drop_" + GetBlockSpec(block).name);

    auto& tr = m_registry.Emplace<forge::math::Transform>(item.entity);
    tr.position = item.position;
    tr.rotation = glm::angleAxis(item.spinYaw, forge::math::Vec3{0.0f, 1.0f, 0.0f});

    forge::assets::MeshRendererComponent mr;
    mr.meshPath = "block:drop_" + std::to_string(static_cast<int>(block));
    const auto& sp = GetBlockSpec(block);
    mr.materialPreset = sp.alphaCutout ? "block:cutout" : "block:atlas";
    mr.roughness = 0.72f;
    mr.metallic = 0.04f;
    mr.castShadow = true;
    mr.visible = true;
    m_registry.Emplace<forge::assets::MeshRendererComponent>(item.entity, mr);

    m_drops.push_back(item);
}

void VoxelWorld::StepDrops(float dt, BlockforgeSaveData& save, BlockFrameEvents& ev) {
    const forge::math::Vec3 playerCenter = save.playerPos + forge::math::Vec3{0.0f, 0.85f, 0.0f};
    std::size_t i = 0;
    while (i < m_drops.size()) {
        auto& d = m_drops[i];
        d.ageSec += dt;
        d.pickupDelaySec = std::max(0.0f, d.pickupDelaySec - dt);
        d.spinYaw += 2.2f * dt;

        // Expire old unclaimed items or items that fell beneath bedrock
        if (d.ageSec > 180.0f || d.position.y < 0.4f) {
            if (m_registry.Valid(d.entity)) {
                m_registry.Destroy(d.entity);
            }
            m_drops[i] = m_drops.back();
            m_drops.pop_back();
            continue;
        }

        // Magnet pull & pickup when player is close and pickup delay expired
        if (d.pickupDelaySec <= 0.0f) {
            const forge::math::Vec3 toPlayer = playerCenter - d.position;
            const float dist = glm::length(toPlayer);
            const float horizDist = std::hypot(toPlayer.x, toPlayer.z);
            if (dist < 0.90f) {
                const int leftover = save.AddItem(d.block, d.count);
                if (leftover < d.count) {
                    ev.itemPickedUp = true;
                    ev.affectedBlock = d.block;
                }
                if (leftover <= 0) {
                    if (m_registry.Valid(d.entity)) {
                        m_registry.Destroy(d.entity);
                    }
                    m_drops[i] = m_drops.back();
                    m_drops.pop_back();
                    continue;
                }
                d.count = leftover;
            }
            if (dist < 2.25f && horizDist < 1.95f && dist > 1e-4f) {
                const forge::math::Vec3 pull = (toPlayer / dist) * 9.5f;
                d.velocity = glm::mix(d.velocity, pull, std::min(1.0f, dt * 10.0f));
            }
        }

        // Gravity & axis-separated block collision
        d.velocity.y -= 18.0f * dt;
        const auto solidAt = [&](float px, float py, float pz) {
            const auto& sp = GetBlockSpec(GetBlock(static_cast<int>(std::floor(px)),
                                                   static_cast<int>(std::floor(py)),
                                                   static_cast<int>(std::floor(pz))));
            if (!sp.solid) return false;
            const float relY = py - std::floor(py);
            return relY <= sp.blockHeight + 0.02f;
        };

        const float nextX = d.position.x + d.velocity.x * dt;
        if (!solidAt(nextX, d.position.y + 0.12f, d.position.z)) {
            d.position.x = nextX;
        } else {
            d.velocity.x *= -0.35f;
        }
        const float nextZ = d.position.z + d.velocity.z * dt;
        if (!solidAt(d.position.x, d.position.y + 0.12f, nextZ)) {
            d.position.z = nextZ;
        } else {
            d.velocity.z *= -0.35f;
        }

        const float nextY = d.position.y + d.velocity.y * dt;
        const int bx = static_cast<int>(std::floor(d.position.x));
        const int by = static_cast<int>(std::floor(nextY));
        const int bz = static_cast<int>(std::floor(d.position.z));
        const BlockId belowId = GetBlock(bx, by, bz);
        const auto& belowSp = GetBlockSpec(belowId);
        const float topY = static_cast<float>(by) + belowSp.blockHeight;
        if (d.velocity.y <= 0.0f && belowSp.solid && nextY <= topY) {
            d.position.y = topY;
            d.velocity.y = 0.0f;
            d.velocity.x *= std::max(0.0f, 1.0f - dt * 8.0f);
            d.velocity.z *= std::max(0.0f, 1.0f - dt * 8.0f);
        } else {
            d.position.y = std::max(1.0f, nextY);
        }

        // Merge with an earlier matching drop nearby
        bool merged = false;
        for (std::size_t j = 0; j < i; ++j) {
            auto& other = m_drops[j];
            if (other.block == d.block && other.count + d.count <= 64 &&
                glm::length(other.position - d.position) < 0.75f &&
                other.ageSec > 0.35f && d.ageSec > 0.35f) {
                other.count += d.count;
                if (m_registry.Valid(d.entity)) {
                    m_registry.Destroy(d.entity);
                }
                m_drops[i] = m_drops.back();
                m_drops.pop_back();
                merged = true;
                break;
            }
        }
        if (merged) {
            continue;
        }

        if (m_registry.Valid(d.entity)) {
            auto& tr = m_registry.Get<forge::math::Transform>(d.entity);
            const float bob = std::sin(d.ageSec * 3.4f + d.spinYaw) * 0.055f + 0.06f;
            tr.position = {d.position.x, d.position.y + bob, d.position.z};
            tr.rotation = glm::angleAxis(d.spinYaw, forge::math::Vec3{0.0f, 1.0f, 0.0f});
        }
        ++i;
    }
}

forge::render::RenderSettings VoxelWorld::BuildRenderSettings(bool lowPowerMode,
                                                              float timeOfDay) const {
    BlockforgeSaveData defaults;
    return BuildRenderSettings(defaults, lowPowerMode, timeOfDay);
}

} // namespace blockforge
