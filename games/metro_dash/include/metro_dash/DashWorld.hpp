#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Math.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/render/Renderer.hpp"
#include "metro_dash/DashData.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace metro_dash {

enum class ObstacleKind : std::uint8_t {
    LowBarrier = 0,
    HighBarrier,
    StationaryTrain,
    MovingTrain,
    Ramp
};

struct DashFrameEvents {
    bool coinPicked{false};
    bool powerupPicked{false};
    bool dashed{false};
    bool jumped{false};
    bool rolled{false};
    bool stumbled{false};
    bool boardActivated{false};
    bool boardSaved{false};
    bool crashed{false};
};

struct HudBanner {
    std::string text;
    forge::math::Vec4 color{1.0f, 0.85f, 0.18f, 1.0f};
    float age{0.0f};
    float duration{1.4f};
};

/// @brief 3D 3-lane endless runner world, obstacle collision, power-ups, and GPU skeletal poses.
class DashWorld {
public:
    static constexpr float kChunkLength = 30.0f;

    void AttachRenderer(forge::render::Renderer* renderer);

    void StartRun(const DashSaveData& save, int charIdx, bool attractMode = false);
    void Shutdown();

    void RequestLaneLeft();
    void RequestLaneRight();
    void RequestJump();
    void RequestRoll();
    bool RequestActivateHoverboard(DashSaveData& save);

    DashFrameEvents Step(float dt, const DashSaveData& save, forge::core::JobSystem& jobs);

    [[nodiscard]] forge::render::RenderCamera BuildCamera(float aspectRatio,
                                                          bool menuPreview = false) const;
    [[nodiscard]] forge::render::RenderSettings BuildRenderSettings(bool lowPowerMode) const;
    [[nodiscard]] const std::vector<forge::math::Mat4>& BoneMatrices() const { return m_bones; }
    [[nodiscard]] const forge::ecs::Registry& Registry() const { return m_registry; }
    [[nodiscard]] const std::deque<HudBanner>& Banners() const { return m_banners; }

    [[nodiscard]] int TargetLane() const { return m_targetLane; }
    [[nodiscard]] float PlayerX() const { return m_playerX; }
    [[nodiscard]] float PlayerY() const { return m_playerY; }
    [[nodiscard]] float PlayerZ() const { return m_playerZ; }
    [[nodiscard]] float SpeedMps() const { return m_speed; }
    [[nodiscard]] float DistanceMeters() const { return -m_playerZ; }
    [[nodiscard]] int RunScore() const { return static_cast<int>(m_score); }
    [[nodiscard]] int RunCoins() const { return m_runCoins; }
    [[nodiscard]] int ScoreMultiplier() const { return m_multTimer > 0.0f ? 2 : 1; }
    [[nodiscard]] bool IsGrounded() const { return m_grounded; }
    [[nodiscard]] bool IsRolling() const { return m_rollTimer > 0.0f; }
    [[nodiscard]] bool IsJetpackActive() const { return m_jetpackTimer > 0.0f; }
    [[nodiscard]] bool IsBoardActive() const { return m_boardTimer > 0.0f; }
    [[nodiscard]] bool IsGameOver() const { return m_gameOver; }
    [[nodiscard]] float GuardProximity() const { return m_guardTimer; }

    [[nodiscard]] float MagnetFraction(const DashSaveData& save) const;
    [[nodiscard]] float JetpackFraction(const DashSaveData& save) const;
    [[nodiscard]] float SneakersFraction(const DashSaveData& save) const;
    [[nodiscard]] float MultiplierFraction(const DashSaveData& save) const;
    [[nodiscard]] float BoardFraction() const;

    // Deterministic obstacle injection helper for unit tests
    void InjectTestObstacle(ObstacleKind kind, int lane, float zCenter);
    void InjectTestCoin(int lane, float y, float zPos);
    void GrantPowerupForTest(PowerupType type, const DashSaveData& save);
    void SetHoverboardForTest(float seconds);

private:
    struct ChunkRecord {
        int index{0};
        std::vector<forge::ecs::Entity> entities;
    };

    struct ObstacleRec {
        int chunkIndex{0};
        ObstacleKind kind{ObstacleKind::LowBarrier};
        int lane{0};
        float zCenter{0.0f};
        float zHalfLen{0.5f};
        bool cleared{false};
        forge::ecs::Entity entity{forge::ecs::kNullEntity};
    };

    struct PickupRec {
        int chunkIndex{0};
        bool isPowerup{false};
        PowerupType pType{PowerupType::Magnet};
        forge::math::Vec3 pos{0.0f};
        bool collected{false};
        forge::ecs::Entity entity{forge::ecs::kNullEntity};
    };

    void EnsureChunksAhead();
    void SpawnChunk(int chunkIdx);
    void PruneOldChunks();
    void AddObstacle(int chunkIdx,
                     ObstacleKind kind,
                     int lane,
                     float zCenter,
                     int variant = 0);
    void AddCoinLine(int chunkIdx,
                     int lane,
                     float startZ,
                     int count,
                     float stepZ,
                     float baseY,
                     bool jumpArc = false);
    void AddPowerupPickup(int chunkIdx, PowerupType type, int lane, float y, float zPos);
    void AddBanner(const std::string& text, const forge::math::Vec4& col);
    void SpawnBurst(const forge::math::Vec3& pos,
                    const forge::math::Vec4& col,
                    int count,
                    float speed);
    [[nodiscard]] float EvaluateFloorY(float px, float pz, float curY) const;
    void UpdateBones(float dt);

    forge::render::Renderer* m_renderer{nullptr};
    forge::ecs::Registry m_registry;

    int m_charIdx{0};
    bool m_attractMode{false};
    bool m_gameOver{false};

    forge::ecs::Entity m_sunEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_runnerEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_guardEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_boardEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_trailEmitter{forge::ecs::kNullEntity};
    forge::ecs::Entity m_burstEmitter{forge::ecs::kNullEntity};
    forge::ecs::Entity m_runnerLight{forge::ecs::kNullEntity};

    int m_targetLane{0};
    int m_prevSafeLane{0};
    float m_playerX{0.0f};
    float m_playerY{0.0f};
    float m_playerZ{0.0f};
    float m_velY{0.0f};
    float m_speed{16.5f};
    float m_stridePhase{0.0f};
    float m_bankAngle{0.0f};

    bool m_grounded{true};
    float m_coyoteTimer{0.0f};
    float m_rollTimer{0.0f};
    float m_magnetTimer{0.0f};
    float m_jetpackTimer{0.0f};
    float m_sneakerTimer{0.0f};
    float m_multTimer{0.0f};
    float m_boardTimer{0.0f};
    float m_invulnTimer{0.0f};
    float m_guardTimer{3.5f}; // guard starts visible chasing behind station departure
    float m_jetCoinAccum{0.0f};
    float m_runTime{0.0f};

    float m_camX{0.0f};
    float m_camY{3.5f};
    float m_camDist{6.4f};

    double m_score{0.0};
    int m_runCoins{0};
    bool m_pendingLaneDashAudio{false};
    bool m_pendingJumpAudio{false};
    bool m_pendingRollAudio{false};

    std::uint32_t m_rng{0x9E3779B9u};
    int m_nextChunkIdx{0};
    std::deque<ChunkRecord> m_chunks;
    std::vector<ObstacleRec> m_obstacles;
    std::vector<PickupRec> m_pickups;
    std::deque<HudBanner> m_banners;
    std::vector<forge::math::Mat4> m_bones;
};

} // namespace metro_dash
