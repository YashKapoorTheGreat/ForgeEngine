#pragma once

#include "hollowveil/HollowData.hpp"

#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/render/Renderer.hpp"

#include <deque>
#include <string>
#include <vector>

namespace hollowveil {

enum class SlashDir : std::uint8_t {
    Forward = 0,
    Up = 1,
    Down = 2,
};

struct HollowInput {
    bool left{false};
    bool right{false};
    bool up{false};
    bool down{false};
    bool jumpHeld{false};
    bool jumpPressed{false};
    bool dashPressed{false};
    bool slashPressed{false};
    bool healPressed{false};
    bool interactPressed{false};
};

struct HollowFrameEvents {
    bool jumped{false};
    bool doubleJumped{false};
    bool dashed{false};
    bool slashed{false};
    bool hitEnemy{false};
    bool pogoBounced{false};
    bool playerDamaged{false};
    bool healed{false};
    bool relicUnlocked{false};
    bool restedBench{false};
    bool bossDefeated{false};
};

struct FloatingBanner {
    std::string text;
    forge::math::Vec4 color{1.0f};
    float age{0.0f};
    float duration{1.4f};
};

class HollowWorld {
public:
    void AttachRenderer(forge::render::Renderer* renderer);
    void StartSession(const HollowSaveData& save, bool attractMode = false);
    void Shutdown();

    HollowFrameEvents Step(float dt,
                           const HollowInput& input,
                           HollowSaveData& save,
                           forge::core::JobSystem& jobs);

    [[nodiscard]] forge::render::RenderCamera BuildCamera(float aspectRatio) const;
    [[nodiscard]] forge::render::RenderSettings BuildRenderSettings(bool lowPowerMode) const;

    [[nodiscard]] const forge::ecs::Registry& Registry() const { return m_registry; }
    [[nodiscard]] forge::ecs::Registry& Registry() { return m_registry; }

    [[nodiscard]] int Masks() const { return m_masks; }
    [[nodiscard]] int MaxMasks() const { return m_maxMasks; }
    [[nodiscard]] int Soul() const { return m_soul; }
    [[nodiscard]] int CurrentZone() const { return ZoneForWorldX(m_playerX); }
    [[nodiscard]] forge::math::Vec2 PlayerPos() const { return {m_playerX, m_playerY}; }
    [[nodiscard]] forge::math::Vec2 PlayerVel() const { return {m_velX, m_velY}; }
    [[nodiscard]] bool IsGrounded() const { return m_grounded; }
    [[nodiscard]] bool IsWallSliding() const { return m_wallSliding; }
    [[nodiscard]] bool IsDashing() const { return m_dashTimer > 0.0f; }
    [[nodiscard]] bool IsGameOver() const { return m_gameOver; }
    [[nodiscard]] bool IsVictory() const { return m_victory; }
    [[nodiscard]] bool NearBench() const { return m_nearBench; }
    [[nodiscard]] float RunTimeSeconds() const { return m_runTime; }
    [[nodiscard]] bool BossActive() const { return m_bossLocked && !m_bossDead; }
    [[nodiscard]] float BossHpFraction() const {
        return m_bossMaxHp > 0 ? static_cast<float>(m_bossHp) / static_cast<float>(m_bossMaxHp)
                               : 0.0f;
    }
    [[nodiscard]] const std::array<bool, kNumZones>& VisitedZones() const { return m_visitedZones; }
    [[nodiscard]] const std::deque<FloatingBanner>& Banners() const { return m_banners; }
    [[nodiscard]] const HollowTilemap& Tilemap() const { return m_tilemap; }

    // Deterministic helpers for automated verification & captures
    void TeleportForTest(float x, float y);
    void GrantSoulForTest(int amount);
    void DamagePlayerForTest(int masks);
    [[nodiscard]] int AliveEnemyCount() const;

private:
    enum class EnemyKind : std::uint8_t { Crawler = 0, Buzzer = 1, Sentinel = 2, WardenBoss = 3 };

    struct EnemyRec {
        EnemyKind kind{EnemyKind::Crawler};
        forge::math::Vec2 pos{0.0f};
        forge::math::Vec2 vel{0.0f};
        float halfW{0.42f};
        float halfH{0.42f};
        int hp{3};
        int maxHp{3};
        int facing{1};
        float patrolMinX{0.0f};
        float patrolMaxX{10.0f};
        float actionTimer{0.0f};
        float hitFlash{0.0f};
        bool alive{true};
        bool bossTriggered{false};
        int bossPhase{1};
        forge::ecs::Entity entity{forge::ecs::kNullEntity};
    };

    struct VoidOrbRec {
        forge::math::Vec2 pos{0.0f};
        forge::math::Vec2 vel{0.0f};
        float age{0.0f};
        forge::ecs::Entity entity{forge::ecs::kNullEntity};
    };

    void BuildWorldEntities(const HollowSaveData& save);
    void SpawnEnemy(EnemyKind kind, float x, float y, float minX, float maxX, int hp);
    void SpawnBurst(const forge::math::Vec3& pos, const forge::math::Vec4& col, int count, float spd);
    void AddBanner(const std::string& text, const forge::math::Vec4& col);

    bool IsSolidAtGrid(int gx, int gy) const;
    bool IsPlatformAtGrid(int gx, int gy) const;
    bool IsSpikeAtAABB(float cx, float cy, float hw, float hh) const;
    void MoveAndCollide(float dt, bool dropThrough);

    forge::render::Renderer* m_renderer{nullptr};
    forge::ecs::Registry m_registry;
    HollowTilemap m_tilemap;

    bool m_attractMode{false};
    bool m_gameOver{false};
    bool m_victory{false};

    float m_playerX{6.0f};
    float m_playerY{6.0f};
    float m_velX{0.0f};
    float m_velY{0.0f};
    int m_facing{1};
    bool m_grounded{false};
    bool m_wallSliding{false};
    int m_wallDir{0};
    float m_coyoteTimer{0.0f};
    float m_jumpBufferTimer{0.0f};
    bool m_doubleJumpAvail{false};
    float m_dashTimer{0.0f};
    float m_dashCooldown{0.0f};
    bool m_dashAvailInAir{true};
    float m_slashTimer{0.0f};
    float m_slashCooldown{0.0f};
    SlashDir m_slashDir{SlashDir::Forward};
    bool m_slashHitThisSwing{false};
    float m_invulnTimer{0.0f};
    float m_hitStopTimer{0.0f};
    float m_shakeTimer{0.0f};
    float m_shakeAmp{0.0f};
    bool m_nearBench{false};

    int m_masks{kMaxMasks};
    int m_maxMasks{kMaxMasks};
    int m_soul{34};
    float m_runTime{0.0f};

    bool m_bossLocked{false};
    bool m_bossDead{false};
    int m_bossHp{24};
    int m_bossMaxHp{24};

    float m_camX{8.0f};
    float m_camY{8.0f};

    std::array<bool, kNumZones> m_visitedZones{true, false, false, false};
    std::deque<FloatingBanner> m_banners;

    forge::ecs::Entity m_sunEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_lanternEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_playerEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_slashEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_bench1Entity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_bench2Entity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_wallRelicEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_wingsRelicEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_bossGateEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity m_burstEmitter{forge::ecs::kNullEntity};
    forge::ecs::Entity m_dashEmitter{forge::ecs::kNullEntity};

    std::vector<EnemyRec> m_enemies;
    std::vector<VoidOrbRec> m_orbs;
    std::vector<forge::ecs::Entity> m_benchCoords;
};

} // namespace hollowveil
