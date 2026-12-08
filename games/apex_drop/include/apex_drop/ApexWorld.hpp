#pragma once

#include "apex_drop/ApexData.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/net/NetSession.hpp"
#include "forge/render/Renderer.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace apex_drop {

enum class NetMode : std::uint8_t {
    Solo = 0,
    HostLan,
    ClientLan
};

struct ApexInput {
    bool forward{false};
    bool backward{false};
    bool left{false};
    bool right{false};
    bool jumpPressed{false};
    bool gliderTogglePressed{false};
    bool sprint{false};
    bool fireHeld{false};
    bool reloadPressed{false};
    bool medkitPressed{false};
    bool lootPressed{false};
    int selectSlot{-1};
    float lookYawDelta{0.0f};
    float lookPitchDelta{0.0f};
};

struct ApexFrameEvents {
    bool fired{false};
    bool reloaded{false};
    bool hitEnemy{false};
    bool eliminatedEnemy{false};
    bool looted{false};
    bool healed{false};
    bool playerDamaged{false};
    bool victory{false};
    bool eliminated{false};
    WeaponType weaponFired{WeaponType::Pistol};
    std::string killFeedText;
};

struct CombatantState {
    std::uint32_t id{0};
    bool isPlayer{false};
    float x{0.0f};
    float y{24.0f};
    float z{0.0f};
    float vy{0.0f};
    float yaw{0.0f};
    int hp{100};
    int shield{0};
    int medkits{1};
    int kills{0};
    bool alive{true};
    bool grounded{false};
    bool parachuting{true};
    WeaponType weapon{WeaponType::Pistol};
    int ammoInMag{12};
    int reserveAmmo{48};
    float fireCooldown{0.0f};
    float reloadTimer{0.0f};
    float aiDecisionTimer{0.0f};
    std::vector<forge::math::IVec2> path;
    std::size_t pathIdx{0};
    forge::ecs::Entity meshEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity gliderEntity{forge::ecs::kNullEntity};
};

struct LootPickup {
    std::uint32_t id{0};
    LootType type{LootType::WeaponRifle};
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    bool collected{false};
    forge::ecs::Entity entity{forge::ecs::kNullEntity};
};

struct TracerBolt {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    float vx{0.0f};
    float vy{0.0f};
    float vz{0.0f};
    std::uint32_t ownerId{0};
    int damage{18};
    float ttl{0.0f};
    bool active{false};
    forge::ecs::Entity entity{forge::ecs::kNullEntity};
};

struct StormZone {
    float centerX{0.0f};
    float centerZ{0.0f};
    float currentRadius{86.0f};
    float targetRadius{58.0f};
    int stage{1};
    float holdTimer{14.0f};
    float dps{3.0f};
};

class ApexWorld {
public:
    void AttachRenderer(forge::render::Renderer* renderer);
    void StartMatch(const ApexSaveData& save,
                    NetMode netMode = NetMode::Solo,
                    const std::string& hostIp = "127.0.0.1",
                    std::uint16_t port = 27015);
    void Shutdown();

    ApexFrameEvents Step(float dt, const ApexInput& input);

    [[nodiscard]] forge::render::RenderCamera BuildCamera(float aspectRatio) const;
    [[nodiscard]] forge::render::RenderSettings BuildRenderSettings(bool lowPowerMode) const;
    [[nodiscard]] const forge::ecs::Registry& Registry() const { return m_registry; }
    [[nodiscard]] forge::ecs::Registry& Registry() { return m_registry; }

    [[nodiscard]] const CombatantState& Player() const { return m_actors[0]; }
    [[nodiscard]] const std::vector<CombatantState>& Actors() const { return m_actors; }
    [[nodiscard]] const std::vector<LootPickup>& Pickups() const { return m_pickups; }
    [[nodiscard]] const IslandLayout& Layout() const { return m_layout; }
    [[nodiscard]] const StormZone& Storm() const { return m_storm; }
    [[nodiscard]] int AliveCount() const;
    [[nodiscard]] int PlacementRank() const { return m_placement; }
    [[nodiscard]] bool MatchOver() const { return m_matchOver; }
    [[nodiscard]] bool PlayerWon() const { return m_playerWon; }
    [[nodiscard]] float MatchTimeSec() const { return m_matchTime; }
    [[nodiscard]] bool InStormWarning() const;
    [[nodiscard]] const std::string& NearLootLabel() const { return m_nearLootLabel; }
    [[nodiscard]] NetMode ActiveNetMode() const { return m_netMode; }
    [[nodiscard]] std::size_t ConnectedPeers() const { return m_netSession.PeerCount(); }
    [[nodiscard]] float CameraPitch() const { return m_camPitch; }

    // Test helpers
    void SetPlayerGroundedForTest(float x, float z);
    void ShrinkStormForTest(float newRadius);

private:
    void BuildEntities();
    void MoveCombatant(CombatantState& c, float wishX, float wishZ, float dt);
    void TryFireWeapon(CombatantState& shooter, const forge::math::Vec3& aimDir, ApexFrameEvents& ev);
    void UpdateBots(float dt, ApexFrameEvents& ev);
    void UpdateProjectiles(float dt, ApexFrameEvents& ev);
    void UpdateStorm(float dt, ApexFrameEvents& ev);
    void SyncNetworking(float dt, const ApexInput& input);
    void ApplyDamage(CombatantState& victim, std::uint32_t attackerId, int rawDamage,
                     ApexFrameEvents& ev);
    [[nodiscard]] bool SegmentBlocked(float x0, float y0, float z0,
                                      float x1, float y1, float z1) const;

    forge::render::Renderer* m_renderer{nullptr};
    forge::ecs::Registry m_registry;
    IslandLayout m_layout;

    std::vector<CombatantState> m_actors;
    std::vector<LootPickup> m_pickups;
    std::vector<TracerBolt> m_tracers;
    StormZone m_storm;

    forge::ecs::Entity m_sunEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_stormEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_burstEmitter{forge::ecs::kNullEntity};

    float m_camPitch{-0.22f};
    float m_matchTime{0.0f};
    float m_bobTime{0.0f};
    float m_stormDmgAccum{0.0f};
    bool m_matchOver{false};
    bool m_playerWon{false};
    int m_placement{16};
    std::uint32_t m_rngState{99173U};
    std::string m_nearLootLabel;

    NetMode m_netMode{NetMode::Solo};
    forge::net::LanSession m_netSession;
    forge::net::SnapshotBuffer m_snapshotBuf{0.10f};
    float m_netBroadcastAccum{0.0f};
    std::uint32_t m_netSeq{0};
    std::uint32_t m_clientSeq{0};
};

} // namespace apex_drop
