#pragma once

#include "blockforge/VoxelData.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Math.hpp"
#include "forge/gameplay/CharacterMotor.hpp"
#include "forge/gameplay/GameCameras.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/render/Renderer.hpp"

#include <cstddef>
#include <cstdint>
#include <future>
#include <unordered_map>
#include <vector>

namespace blockforge {

struct BlockInput {
    bool forward{false};
    bool backward{false};
    bool left{false};
    bool right{false};
    bool jump{false};
    bool jumpPressed{false};
    bool descend{false};
    bool sprint{false};
    bool flyTogglePressed{false};
    bool breakPressed{false};
    bool breakHeld{false};
    bool placePressed{false};
    bool dropPressed{false};
    bool dropStack{false};
    int selectSlot{-1};
    int scrollDelta{0};
    float lookDeltaX{0.0f};
    float lookDeltaY{0.0f};
    forge::math::Vec2 analogMove{0.0f}; ///< Optional analog move wish (x=right, y=forward) [-1..1]
};

struct BlockFrameEvents {
    bool blockBroken{false};
    bool blockPlaced{false};
    bool stepped{false};
    bool jumped{false};
    bool hurt{false};
    bool mobHit{false};
    bool openCraftingTable{false};
    bool itemDropped{false};
    bool itemPickedUp{false};
    BlockId affectedBlock{BlockId::Air};
};

struct VoxelHit {
    bool hit{false};
    int bx{0};
    int by{0};
    int bz{0};
    int nx{0};
    int ny{0};
    int nz{0};
    float dist{0.0f};
    BlockId block{BlockId::Air};
};

enum class MobKind : std::uint8_t {
    Sheep = 0,
    Slime = 1
};

struct MobEntity {
    std::uint32_t id{0};
    MobKind kind{MobKind::Sheep};
    forge::ecs::Entity entity{forge::ecs::kNullEntity};
    forge::math::Vec3 position{0.0f};
    forge::math::Vec3 velocity{0.0f};
    float yaw{0.0f};
    float health{8.0f};
    float maxHealth{8.0f};
    float aiTimer{0.0f};
    float hopTimer{0.0f};
    float attackCooldown{0.0f};
    float hitFlash{0.0f};
};

struct DroppedItem {
    std::uint32_t id{0};
    BlockId block{BlockId::Air};
    int count{1};
    forge::ecs::Entity entity{forge::ecs::kNullEntity};
    forge::math::Vec3 position{0.0f};
    forge::math::Vec3 velocity{0.0f};
    float ageSec{0.0f};
    float pickupDelaySec{0.25f};
    float spinYaw{0.0f};
};

class VoxelWorld {
public:
    static constexpr int kViewRadius = 3; // Default 7x7 chunks (configurable 2..5 at runtime)

    void AttachRenderer(forge::render::Renderer* renderer);
    void StartSession(BlockforgeSaveData& save, forge::core::JobSystem& jobs);
    void Shutdown();

    void SetViewRadius(int radius, const BlockforgeSaveData& save, forge::core::JobSystem& jobs);
    [[nodiscard]] int ViewRadius() const { return m_viewRadius; }

    BlockFrameEvents Step(float dt,
                          const BlockInput& input,
                          BlockforgeSaveData& save,
                          forge::core::JobSystem& jobs);

    void UpdateFrustumCulling(const forge::render::RenderCamera& camera);

    [[nodiscard]] forge::render::RenderCamera BuildCamera(const BlockforgeSaveData& save,
                                                           float aspectRatio) const;
    [[nodiscard]] forge::render::RenderSettings BuildRenderSettings(const BlockforgeSaveData& save,
                                                                    bool lowPowerMode,
                                                                    float timeOfDay) const;
    [[nodiscard]] forge::render::RenderSettings BuildRenderSettings(bool lowPowerMode,
                                                                    float timeOfDay) const;

    [[nodiscard]] forge::ecs::Registry& Registry() { return m_registry; }
    [[nodiscard]] const forge::ecs::Registry& Registry() const { return m_registry; }
    [[nodiscard]] const forge::render::ParticleRenderBatch& ParticleBatch() const {
        return m_particleBatch;
    }

    [[nodiscard]] bool IsFlying() const { return m_flying; }
    [[nodiscard]] bool IsUnderwater() const { return m_underwater; }
    [[nodiscard]] bool IsGrounded() const { return m_motor.IsGrounded(); }
    [[nodiscard]] float MiningProgress() const { return m_breakProgress; }
    [[nodiscard]] float HurtFlashAlpha() const { return m_hurtFlash; }
    [[nodiscard]] const VoxelHit& CurrentTarget() const { return m_lastHit; }

    [[nodiscard]] int LoadedChunkCount() const { return static_cast<int>(m_chunks.size()); }
    [[nodiscard]] int VisibleChunkCount() const { return static_cast<int>(m_visibleChunkCount); }
    [[nodiscard]] std::size_t GreedyQuadTotal() const { return m_totalGreedyQuads; }
    [[nodiscard]] std::size_t CandidateFaceTotal() const { return m_totalCandidateFaces; }
    [[nodiscard]] const std::vector<MobEntity>& Mobs() const { return m_mobs; }
    [[nodiscard]] const std::vector<DroppedItem>& DroppedItems() const { return m_drops; }
    [[nodiscard]] const forge::gameplay::CharacterMotor& Motor() const { return m_motor; }

    void SpawnItemDrop(BlockId block,
                       int count,
                       const forge::math::Vec3& worldPos,
                       const forge::math::Vec3& initVel,
                       float pickupDelaySec = 0.28f);

    [[nodiscard]] BlockId GetBlock(int wx, int wy, int wz) const;
    void SetBlock(int wx, int wy, int wz, BlockId id, BlockforgeSaveData& save);
    [[nodiscard]] VoxelHit RaycastVoxel(const forge::math::Vec3& origin,
                                        const forge::math::Vec3& dir,
                                        float maxDist) const;

private:
    struct ChunkEntry {
        VoxelChunk chunk;
        forge::ecs::Entity opaqueEntity{forge::ecs::kNullEntity};
        forge::ecs::Entity cutoutEntity{forge::ecs::kNullEntity};
        forge::ecs::Entity waterEntity{forge::ecs::kNullEntity};
        std::uint32_t greedyQuads{0};
        std::uint32_t candidateFaces{0};
        bool hasCutoutGeo{false};
        bool hasWaterGeo{false};
        bool dirty{true};
        bool buildInFlight{false};
    };

    struct PendingMeshResult {
        int cx{0};
        int cz{0};
        ChunkMeshOutput output;
    };

    void UpdateChunkStreaming(const BlockforgeSaveData& save, forge::core::JobSystem& jobs);
    void PrepareChunkInput(int cx, int cz, const BlockforgeSaveData& save, ChunkMeshInput& out) const;
    void ApplyChunkMeshOutput(ChunkEntry& entry, const ChunkMeshOutput& output);
    void ScheduleChunkBuild(int cx, int cz, const BlockforgeSaveData& save, forge::core::JobSystem& jobs);
    void RebuildChunkSync(int cx, int cz, const BlockforgeSaveData& save);
    void PollAsyncMeshes();
    void RefreshMetricsAndLights(const BlockforgeSaveData& save);
    void StepMobs(float dt, BlockforgeSaveData& save, BlockFrameEvents& ev);
    void StepDrops(float dt, BlockforgeSaveData& save, BlockFrameEvents& ev);
    void EmitBurstAt(const forge::math::Vec3& worldPos, BlockId blockId, std::uint32_t count);
    void RespawnPlayer(BlockforgeSaveData& save);

    [[nodiscard]] bool CollidesSolidAabb(const forge::math::Vec3& minB,
                                         const forge::math::Vec3& maxB) const;
    [[nodiscard]] bool OverlapsPlayer(int bx, int by, int bz, const forge::math::Vec3& pos) const;
    [[nodiscard]] forge::math::Vec3 FindSafeSpawnPos(std::uint32_t seed) const;

    forge::ecs::Registry m_registry;
    forge::render::Renderer* m_renderer{nullptr};
    forge::ecs::Entity m_sunEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_selectionEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_heldLightEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_particleEntity{forge::ecs::kNullEntity};
    std::vector<forge::ecs::Entity> m_beaconLights;

    std::unordered_map<std::int64_t, ChunkEntry> m_chunks;
    std::vector<std::future<PendingMeshResult>> m_pendingMeshes;
    std::vector<MobEntity> m_mobs;
    std::vector<DroppedItem> m_drops;
    std::uint32_t m_nextDropId{1};

    forge::gameplay::FixedTimestepLoop m_timestep;
    forge::gameplay::CharacterMotor m_motor;
    forge::gameplay::FirstPersonCamera m_fpCamera;
    forge::render::ParticleRenderBatch m_particleBatch;

    forge::math::Vec3 m_flyPos{8.5f, 20.0f, 8.5f};
    forge::math::Vec3 m_flyVel{0.0f};
    forge::math::Vec3 m_lastStepSyncPos{0.0f};
    bool m_hasStepped{false};
    bool m_flying{false};
    bool m_underwater{false};
    bool m_prevJumpDown{false};
    bool m_prevInWater{false};
    int m_viewRadius{kViewRadius};
    float m_airPeakY{0.0f};
    float m_stepAccum{0.0f};
    float m_hurtFlash{0.0f};
    float m_hungerDrainTimer{0.0f};
    float m_campfireEmitTimer{0.0f};

    int m_breakTargetX{0};
    int m_breakTargetY{-999};
    int m_breakTargetZ{0};
    float m_breakProgress{0.0f};
    float m_chipEmitTimer{0.0f};

    std::size_t m_visibleChunkCount{0};
    std::size_t m_totalGreedyQuads{0};
    std::size_t m_totalCandidateFaces{0};
    VoxelHit m_lastHit;
};

} // namespace blockforge
