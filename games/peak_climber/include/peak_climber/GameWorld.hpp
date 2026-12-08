#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Math.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/physics/Physics2D.hpp"
#include "forge/render/Renderer.hpp"
#include "peak_climber/GameData.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace peak_climber {

enum class GameOverReason : std::uint8_t {
    None = 0,
    NeckFlip,
    OutOfFuel
};

struct TrickPopup {
    std::string text;
    forge::math::Vec4 color{1.0f, 0.85f, 0.20f, 1.0f};
    float age{0.0f};
    float lifetime{1.6f};
};

struct FrameEvents {
    bool coinPicked{false};
    bool fuelPicked{false};
    bool trickAwarded{false};
    bool landedHard{false};
    bool crashed{false};
    bool outOfFuel{false};
    bool milestoneReached{false};
};

enum class CameraFraming : std::uint8_t {
    Driving = 0,
    MenuRight,
    GarageCenter
};

/// @brief Complete 2D Box2D vehicle simulation + 2.5D PBR ECS scene for Peak Climber.
class GameWorld {
public:
    static constexpr float kChunkWidth = 28.0f;

    void AttachRenderer(forge::render::Renderer* renderer);

    void StartRun(const GameSaveData& save, int stageIdx, int vehicleIdx, bool attractMode = false);
    void Shutdown();

    FrameEvents StepFixed(float dt, bool gas, bool brake);
    void UpdateVisuals(float dt,
                       forge::core::JobSystem& jobs,
                       CameraFraming framing = CameraFraming::Driving,
                       float physicsAlpha = 1.0f);

    [[nodiscard]] forge::render::RenderCamera BuildCamera(float aspectRatio) const;
    [[nodiscard]] forge::render::RenderSettings BuildRenderSettings(bool lowPowerMode) const;

    [[nodiscard]] const forge::ecs::Registry& Registry() const { return m_registry; }
    [[nodiscard]] const std::deque<TrickPopup>& Popups() const { return m_popups; }

    [[nodiscard]] int StageIndex() const { return m_stageIdx; }
    [[nodiscard]] int VehicleIndex() const { return m_vehicleIdx; }
    [[nodiscard]] float DistanceMeters() const { return m_distanceMeters; }
    [[nodiscard]] float SpeedKmh() const { return m_speedKmh; }
    [[nodiscard]] float NormalizedRpm() const { return m_normalizedRpm; }
    [[nodiscard]] float FuelFraction() const;
    [[nodiscard]] float ChassisAngleDeg() const;
    [[nodiscard]] forge::math::Vec2 VehiclePosition() const;
    [[nodiscard]] int RunCoinsCollected() const { return m_runCoins; }
    [[nodiscard]] int RunTrickBonus() const { return m_runTrickBonus; }
    [[nodiscard]] int RunMilestoneBonus() const { return m_runMilestoneBonus; }
    [[nodiscard]] GameOverReason CrashReason() const { return m_gameOverReason; }
    [[nodiscard]] bool IsGameOver() const { return m_gameOverReason != GameOverReason::None; }

private:
    struct ChunkRecord {
        int chunkIndex{0};
        forge::physics::TerrainChainHandle physicsChain{};
        forge::ecs::Entity terrainEntity{forge::ecs::kNullEntity};
        std::vector<forge::ecs::Entity> decorEntities;
        std::vector<forge::ecs::Entity> pickupEntities;
    };

    struct PickupData {
        float x{0.0f};
        float y{0.0f};
        bool isFuel{false};
        int coinValue{5};
        bool collected{false};
        forge::ecs::Entity entity{forge::ecs::kNullEntity};
    };

    void EnsureChunksAround(float centerX);
    void SpawnChunk(int chunkIndex);
    void PruneChunksBefore(float minX);
    void AddPopup(const std::string& text, const forge::math::Vec4& color);
    void SpawnBurstParticles(const forge::math::Vec3& pos,
                             const forge::math::Vec4& color,
                             int count,
                             float speed);

    forge::render::Renderer* m_renderer{nullptr};
    forge::ecs::Registry m_registry;
    forge::physics::PhysicsWorld2D m_physics;

    int m_stageIdx{0};
    int m_vehicleIdx{0};
    bool m_attractMode{false};
    int m_engineLevel{1};
    int m_suspLevel{1};
    int m_tireLevel{1};
    int m_fuelLevel{1};

    forge::ecs::Entity m_sunEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_headlightEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_chassisEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_headEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_wheelLEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_wheelREntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_strutLEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_strutREntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_exhaustEmitterEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_burstEmitterEntity{forge::ecs::kNullEntity};

    std::uint64_t m_wheelJointL{0};
    std::uint64_t m_wheelJointR{0};
    std::uint64_t m_headWeldJoint{0};

    std::deque<ChunkRecord> m_chunks;
    std::vector<PickupData> m_pickups;
    std::deque<TrickPopup> m_popups;

    struct BodyPose {
        forge::math::Vec3 pos{0.0f};
        forge::math::Quat rot{1.0f, 0.0f, 0.0f, 0.0f};
    };
    struct VehiclePoseSnapshot {
        BodyPose chassis;
        BodyPose head;
        BodyPose wheelL;
        BodyPose wheelR;
        bool valid{false};
    };

    VehiclePoseSnapshot CaptureVehiclePose() const;

    VehiclePoseSnapshot m_prevPose{};
    VehiclePoseSnapshot m_currPose{};

    float m_runTime{0.0f};
    float m_distanceMeters{0.0f};
    int m_nextMilestoneMeters{100};
    float m_speedKmh{0.0f};
    float m_normalizedRpm{0.18f};
    float m_fuel{25.0f};
    float m_maxFuel{25.0f};
    float m_lowFuelTimer{0.0f};
    float m_airTime{0.0f};
    float m_airSpinAccum{0.0f};
    float m_prevChassisAngle{0.0f};
    bool m_wasAirborne{false};
    float m_wheelieTime{0.0f};
    float m_dustSpawnAccum{0.0f};
    float m_camLeadSmooth{2.2f};
    float m_camX{0.0f};
    float m_camY{1.8f};
    float m_camDist{13.5f};

    int m_runCoins{0};
    int m_runTrickBonus{0};
    int m_runMilestoneBonus{0};
    GameOverReason m_gameOverReason{GameOverReason::None};
};

} // namespace peak_climber
