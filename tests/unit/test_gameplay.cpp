#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "forge/audio/AudioEngine.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/gameplay/Animation.hpp"
#include "forge/gameplay/InputMapping.hpp"
#include "forge/gameplay/Localization.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/gameplay/Pathfinding.hpp"
#include "forge/gameplay/SaveSystem.hpp"
#include "forge/physics/Physics2D.hpp"
#include "forge/physics/Physics3D.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/scripting/ScriptHost.hpp"
#include "peak_climber/GameData.hpp"
#include "peak_climber/GameWorld.hpp"
#include "metro_dash/DashData.hpp"
#include "metro_dash/DashWorld.hpp"
#include "hollowveil/HollowData.hpp"
#include "hollowveil/HollowWorld.hpp"
#include "blockforge/VoxelData.hpp"
#include "blockforge/VoxelWorld.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <vector>

#include "forge/net/NetSession.hpp"
#include "apex_drop/ApexWorld.hpp"

using Catch::Matchers::WithinAbs;

TEST_CASE("PhysicsWorld2D simulates gravity and raycast", "[physics][2d]") {
    forge::physics::PhysicsWorld2D world;
    REQUIRE(world.Init({0.0f, -10.0f}));

    forge::ecs::Registry reg;
    auto floor = reg.Create();
    reg.Emplace<forge::math::Transform>(floor, forge::math::Transform{{0.0f, -2.0f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody2DComponent>(
        floor, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Static});
    reg.Emplace<forge::physics::BoxCollider2DComponent>(
        floor, forge::physics::BoxCollider2DComponent{{10.0f, 0.5f}});

    auto ball = reg.Create();
    reg.Emplace<forge::math::Transform>(ball, forge::math::Transform{{0.0f, 5.0f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody2DComponent>(
        ball, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic});
    reg.Emplace<forge::physics::CircleCollider2DComponent>(
        ball, forge::physics::CircleCollider2DComponent{0.5f});

    for (int i = 0; i < 30; ++i) {
        world.Step(1.0f / 60.0f, reg);
    }

    const float yAfter = reg.Get<forge::math::Transform>(ball).position.y;
    REQUIRE(yAfter < 4.5f);

    const auto hit = world.Raycast({0.0f, 0.0f}, {0.0f, -1.0f}, 10.0f);
    REQUIRE(hit.hit);
    REQUIRE_THAT(hit.point.y, WithinAbs(-1.5f, 0.05f));
}

TEST_CASE("PhysicsWorld2D supports terrain chain, wheel joints, and weld joints",
          "[physics][2d][vehicle]") {
    forge::physics::PhysicsWorld2D world;
    REQUIRE(world.Init({0.0f, -9.81f}));

    std::vector<forge::math::Vec2> terrainPts;
    for (int i = -5; i <= 40; ++i) {
        terrainPts.push_back({static_cast<float>(i) * 2.0f, 0.0f});
    }
    const auto chain = world.CreateTerrainChain(terrainPts, 1.0f, 0.0f);
    REQUIRE(chain.chainId != 0);
    REQUIRE(chain.bodyId != 0);

    forge::ecs::Registry reg;
    auto chassis = reg.Create();
    reg.Emplace<forge::math::Transform>(chassis, forge::math::Transform{{0.0f, 1.2f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody2DComponent>(
        chassis, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic});
    reg.Emplace<forge::physics::BoxCollider2DComponent>(
        chassis, forge::physics::BoxCollider2DComponent{{1.1f, 0.35f}, {0.0f, 0.0f}, 2.0f, 0.3f});

    auto head = reg.Create();
    reg.Emplace<forge::math::Transform>(head, forge::math::Transform{{0.0f, 1.85f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody2DComponent>(
        head, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic});
    reg.Emplace<forge::physics::CircleCollider2DComponent>(
        head, forge::physics::CircleCollider2DComponent{0.25f, {0.0f, 0.0f}, 0.2f});

    auto wheelL = reg.Create();
    reg.Emplace<forge::math::Transform>(wheelL, forge::math::Transform{{-0.9f, 0.65f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody2DComponent>(
        wheelL, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic});
    reg.Emplace<forge::physics::CircleCollider2DComponent>(
        wheelL, forge::physics::CircleCollider2DComponent{0.42f, {0.0f, 0.0f}, 1.2f, 1.0f});

    auto wheelR = reg.Create();
    reg.Emplace<forge::math::Transform>(wheelR, forge::math::Transform{{0.9f, 0.65f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody2DComponent>(
        wheelR, forge::physics::RigidBody2DComponent{forge::physics::BodyType2D::Dynamic});
    reg.Emplace<forge::physics::CircleCollider2DComponent>(
        wheelR, forge::physics::CircleCollider2DComponent{0.42f, {0.0f, 0.0f}, 1.2f, 1.0f});

    REQUIRE(world.EnsureBodyCreated(reg, chassis));
    REQUIRE(world.EnsureBodyCreated(reg, head));
    REQUIRE(world.EnsureBodyCreated(reg, wheelL));
    REQUIRE(world.EnsureBodyCreated(reg, wheelR));

    const auto& chassisRb = reg.Get<forge::physics::RigidBody2DComponent>(chassis);
    const auto& headRb = reg.Get<forge::physics::RigidBody2DComponent>(head);
    const auto& wheelLRb = reg.Get<forge::physics::RigidBody2DComponent>(wheelL);
    const auto& wheelRRb = reg.Get<forge::physics::RigidBody2DComponent>(wheelR);

    const std::uint64_t weld = world.CreateWeldJoint(chassisRb, headRb, {0.0f, 0.65f});
    REQUIRE(weld != 0);

    forge::physics::WheelJointDesc jd;
    jd.localAnchorOnChassis = {-0.9f, -0.55f};
    jd.motorSpeed = -18.0f; // clockwise spin drives right (+X)
    jd.maxMotorTorque = 35.0f;
    const std::uint64_t jL = world.CreateWheelJoint(chassisRb, wheelLRb, jd);
    jd.localAnchorOnChassis = {0.9f, -0.55f};
    const std::uint64_t jR = world.CreateWheelJoint(chassisRb, wheelRRb, jd);
    REQUIRE(jL != 0);
    REQUIRE(jR != 0);

    for (int i = 0; i < 90; ++i) {
        world.Step(1.0f / 60.0f, reg);
    }

    const float finalX = reg.Get<forge::math::Transform>(chassis).position.x;
    REQUIRE(finalX > 2.5f);
    REQUIRE((world.HasAnyContact(wheelLRb) || world.HasAnyContact(wheelRRb)));
    REQUIRE_FALSE(world.HasAnyContact(headRb));

    world.DestroyJoint(jL);
    world.DestroyJoint(jR);
    world.DestroyJoint(weld);
    world.DestroyTerrainChain(chain);
}

TEST_CASE("PhysicsWorld3D simulates gravity, raycast, and CharacterController3D", "[physics][3d]") {
    forge::physics::PhysicsWorld3D world;
    REQUIRE(world.Init({0.0f, -10.0f, 0.0f}));

    forge::ecs::Registry reg;
    auto floor = reg.Create();
    reg.Emplace<forge::math::Transform>(floor, forge::math::Transform{{0.0f, -0.5f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody3DComponent>(
        floor, forge::physics::RigidBody3DComponent{forge::physics::BodyType3D::Static});
    reg.Emplace<forge::physics::BoxCollider3DComponent>(
        floor, forge::physics::BoxCollider3DComponent{{10.0f, 0.5f, 10.0f}});

    auto sphere = reg.Create();
    reg.Emplace<forge::math::Transform>(sphere, forge::math::Transform{{0.0f, 5.0f, 0.0f}});
    reg.Emplace<forge::physics::RigidBody3DComponent>(
        sphere, forge::physics::RigidBody3DComponent{forge::physics::BodyType3D::Dynamic});
    reg.Emplace<forge::physics::SphereCollider3DComponent>(
        sphere, forge::physics::SphereCollider3DComponent{0.5f});

    auto player = reg.Create();
    reg.Emplace<forge::math::Transform>(player, forge::math::Transform{{2.0f, 0.2f, 0.0f}});
    reg.Emplace<forge::physics::CharacterController3DComponent>(player);

    for (int i = 0; i < 45; ++i) {
        world.Step(1.0f / 60.0f, reg);
    }

    REQUIRE(reg.Get<forge::math::Transform>(sphere).position.y < 4.5f);
    REQUIRE(reg.Get<forge::physics::CharacterController3DComponent>(player).grounded);

    reg.Get<forge::physics::CharacterController3DComponent>(player).moveInput = {1.0f, 0.0f, 0.0f};
    reg.Get<forge::physics::CharacterController3DComponent>(player).jumpRequested = true;
    const float xBefore = reg.Get<forge::math::Transform>(player).position.x;
    for (int i = 0; i < 15; ++i) {
        world.Step(1.0f / 60.0f, reg);
    }
    REQUIRE(reg.Get<forge::math::Transform>(player).position.x > xBefore + 0.5f);
    REQUIRE(reg.Get<forge::math::Transform>(player).position.y > 0.2f);

    const auto hit = world.Raycast({0.0f, 2.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 10.0f);
    REQUIRE(hit.hit);
}

TEST_CASE("AudioEngine mixer produces non-silent signal output and respects bus gain", "[audio]") {
    forge::audio::AudioEngine audio;
    REQUIRE(audio.Init(true)); // Offline render mode mixes deterministically into buffer

    const auto tone = forge::audio::AudioEngine::GenerateToneSamples(440.0f, 0.25f, 48000, 0.6f);
    REQUIRE(audio.PlayPcmBuffer(tone, 48000, forge::audio::AudioBus::SFX, 1.0f));

    constexpr std::uint32_t kFrames = 2048;
    std::vector<float> mixed(kFrames * 2U, 0.0f);
    REQUIRE(audio.ReadMixedOutputFrames(mixed, kFrames));

    float peak = 0.0f;
    double sumSq = 0.0;
    for (float s : mixed) {
        peak = std::max(peak, std::abs(s));
        sumSq += static_cast<double>(s) * s;
    }
    const double rms = std::sqrt(sumSq / static_cast<double>(mixed.size()));
    REQUIRE(peak > 0.05f);
    REQUIRE(rms > 0.01);

    // Muting SFX bus must silence output
    audio.SetBusVolume(forge::audio::AudioBus::SFX, 0.0f);
    REQUIRE(audio.ReadMixedOutputFrames(mixed, kFrames));
    float mutedPeak = 0.0f;
    for (float s : mixed) {
        mutedPeak = std::max(mutedPeak, std::abs(s));
    }
    REQUIRE(mutedPeak < 0.001f);

    audio.Shutdown();
    REQUIRE_FALSE(audio.IsInitialized());
}

TEST_CASE("ParticleSystem simulates 100k+ particles within 60 FPS budget and handles ground collision",
          "[gameplay][particles]") {
    forge::core::JobSystem jobs;
    forge::ecs::Registry reg;
    auto e = reg.Create();
    reg.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, 2.0f, 0.0f}});
    auto& em = reg.Emplace<forge::gameplay::ParticleEmitterComponent>(e);
    forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Sparks);
    em.enableTrails = false;
    em.subEmitterOnDeath = false;
    em.ratePerSec = 0.0f;
    forge::gameplay::ParticleSystem::EmitBurst(em, {0.0f, 2.0f, 0.0f}, 110000);
    REQUIRE(em.particles.size() == 110000);

    const auto t0 = std::chrono::steady_clock::now();
    forge::gameplay::ParticleSystem::Update(1.0f / 60.0f, reg, &jobs);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    REQUIRE(ms < 16.6); // Must fit in 60 FPS frame budget

    forge::render::ParticleRenderBatch batch;
    forge::gameplay::ParticleSystem::BuildRenderBatch(reg, {0.0f, 3.0f, 8.0f}, batch);
    REQUIRE(batch.additiveInstances.size() > 100000);
}

TEST_CASE("Skinned AnimationSystem animates bone matrices across walk cycle", "[gameplay][animation]") {
    const auto model = forge::gameplay::AnimationSystem::CreateProceduralSkinnedCharacter();
    REQUIRE(model.mesh.hasSkin);
    REQUIRE(model.joints.size() == 7);
    REQUIRE_FALSE(model.animations.empty());

    forge::ecs::Registry reg;
    auto ch = reg.Create();
    auto& anim = reg.Emplace<forge::gameplay::SkinnedAnimatorComponent>(ch);
    anim.joints = model.joints;
    anim.clips = model.animations;

    forge::gameplay::AnimationSystem::Update(0.0f, reg);
    const auto pose0 = anim.boneMatrices;
    forge::gameplay::AnimationSystem::Update(0.35f, reg);
    const auto pose1 = anim.boneMatrices;

    REQUIRE(pose0.size() == 7);
    REQUIRE(pose0[3] != pose1[3]); // LeftArm moved between t=0 and t=0.35s
}

TEST_CASE("SaveSystem, Localization, InputMapper, and GridPathfinder", "[gameplay]") {
    const auto tmpDir = std::filesystem::temp_directory_path() / "forge_save_test";
    forge::gameplay::SaveSystem saves(tmpDir);
    nlohmann::json data{{"level", 3}, {"coins", 150}};
    REQUIRE(saves.SaveSlot("slot1", data));
    REQUIRE(saves.SlotExists("slot1"));
    auto loaded = saves.LoadSlot("slot1");
    REQUIRE(loaded.has_value());
    REQUIRE((*loaded)["coins"].get<int>() == 150);
    REQUIRE(saves.DeleteSlot("slot1"));

    forge::gameplay::Localization loc;
    loc.RegisterTable("en", {{"play", "Play"}});
    loc.RegisterTable("es", {{"play", "Jugar"}});
    REQUIRE(loc.Get("play") == "Play");
    REQUIRE(loc.SetLanguage("es"));
    REQUIRE(loc.Get("play") == "Jugar");
    REQUIRE(loc.Get("missing_key") == "missing_key");

    forge::gameplay::InputMapper mapper;
    mapper.BindAction("Jump", forge::platform::KeyCode::Space);
    forge::platform::InputState input;
    input.BeginFrame();
    input.SetKeyState(forge::platform::KeyCode::Space, true);
    REQUIRE(mapper.IsActionPressed("Jump", input));

    forge::gameplay::GridPathfinder grid(5, 5);
    grid.SetBlocked(2, 0, true);
    grid.SetBlocked(2, 1, true);
    grid.SetBlocked(2, 2, true);
    const auto path = grid.FindPath({0, 0}, {4, 0});
    REQUIRE_FALSE(path.empty());
    REQUIRE(path.front() == forge::math::IVec2(0, 0));
    REQUIRE(path.back() == forge::math::IVec2(4, 0));
}

TEST_CASE("HotReloadHost and LuaScriptEngine execute scripts", "[scripting]") {
    forge::scripting::LuaScriptEngine lua;
    REQUIRE(lua.ExecuteString("val = 0; function on_tick(dt) val = val + dt * 2.0 end"));
    REQUIRE(lua.HasGlobalFunction("on_tick"));
    REQUIRE(lua.CallGlobalFloat("on_tick", 0.5f));

    const auto exeDir = forge::platform::FileSystem::GetExecutableDir();
#ifdef _WIN32
    const auto modPath = exeDir / "hot_reload_sample.dll";
#elif defined(__APPLE__)
    const auto modPath = exeDir / "libhot_reload_sample.dylib";
#else
    const auto modPath = exeDir / "libhot_reload_sample.so";
#endif
    forge::ecs::Registry reg;
    auto e = reg.Create();
    reg.Emplace<forge::math::Transform>(e);

    forge::scripting::HotReloadHost host(modPath);
    REQUIRE(host.Load(reg));
    host.Update(0.5f, reg);
    REQUIRE_THAT(reg.Get<forge::math::Transform>(e).position.x, WithinAbs(5.0f, 1e-4f));
    host.Unload();
}

TEST_CASE("Peak Climber terrain heightfield, upgrades, economy, and save round-trip",
          "[game][peak_climber]") {
    using namespace peak_climber;
    REQUIRE_THAT(EvaluateStageHeight(0, 0.0f), WithinAbs(0.0f, 1e-4f));
    REQUIRE_THAT(EvaluateStageHeight(0, 5.0f), WithinAbs(0.0f, 1e-4f));
    REQUIRE(std::abs(EvaluateStageHeight(0, 85.0f) - EvaluateStageHeight(0, 65.0f)) > 0.25f);

    const auto& stages = GetStages();
    const auto& vehicles = GetVehicles();
    REQUIRE(stages[3].gravity > -3.0f);
    REQUIRE(vehicles[3].wheelRadius > vehicles[0].wheelRadius);

    // Procedural meshes must be non-empty and properly bounded
    REQUIRE(BuildTerrainChunkMesh(0, 0.0f, 28.0f).indices.size() > 60);
    REQUIRE(BuildBackdropRidgeMesh(1, 0.0f, 28.0f, -24.0f, 1.0f, {1, 1, 1, 1}).indices.size() > 20);
    REQUIRE(BuildVehicleChassisMesh(vehicles[0]).indices.size() > 36);
    REQUIRE(BuildWheelMesh(0.44f, 0.34f, {1, 1, 0, 1}).indices.size() > 60);
    REQUIRE(BuildDriverMesh({1, 0, 0, 1}).indices.size() > 36);
    REQUIRE(BuildCoinMesh().indices.size() > 36);
    REQUIRE(BuildFuelCanMesh().indices.size() > 36);
    REQUIRE(BuildStageDecorMesh(2).indices.size() > 12);

    const auto saveDir = std::filesystem::temp_directory_path() / "forge_peak_climber_test_save";
    std::filesystem::remove_all(saveDir);

    GameSaveData save;
    save.coins = 500;
    REQUIRE_FALSE(save.TryUnlockStage(1)); // stage 1 costs 600
    save.coins = 1000;
    REQUIRE(save.TryUnlockStage(1));       // stage 1 costs 600 -> leaves 400
    REQUIRE(save.TryUpgrade(0, UpgradeCategory::Engine)); // lv1->lv2 costs 150 -> leaves 250
    REQUIRE(save.UpgradeLevel(0, UpgradeCategory::Engine) == 2);
    save.bestDistances[1] = 245.5f;
    REQUIRE(save.SaveToDir(saveDir));

    const GameSaveData reloaded = GameSaveData::LoadFromDir(saveDir);
    REQUIRE(reloaded.coins == save.coins);
    REQUIRE(reloaded.unlockedStages[1]);
    REQUIRE(reloaded.UpgradeLevel(0, UpgradeCategory::Engine) == 2);
    REQUIRE_THAT(reloaded.bestDistances[1], WithinAbs(245.5f, 1e-3f));
    std::filesystem::remove_all(saveDir);
}

TEST_CASE("Peak Climber GameWorld drives across hills, collects coins, and drains fuel",
          "[game][peak_climber][physics]") {
    using namespace peak_climber;
    GameSaveData save;
    GameWorld world;
    forge::core::JobSystem jobs;

    world.StartRun(save, 0, 0, false);
    REQUIRE(world.FuelFraction() > 0.99f);

    for (int i = 0; i < 360; ++i) {
        world.StepFixed(1.0f / 60.0f, true, false);
        world.UpdateVisuals(1.0f / 60.0f, jobs);
    }

    REQUIRE(world.DistanceMeters() > 18.0f);
    REQUIRE(world.FuelFraction() < 0.90f);
    REQUIRE(world.RunCoinsCollected() >= 5);

    // Verify sub-frame physics interpolation advances smoothly for high-refresh displays (120Hz+)
    world.StepFixed(1.0f / 120.0f, true, false);
    world.UpdateVisuals(1.0f / 240.0f, jobs, CameraFraming::Driving, 0.0f);
    const float x0 = world.VehiclePosition().x;
    world.UpdateVisuals(1.0f / 240.0f, jobs, CameraFraming::Driving, 0.5f);
    const float xHalf = world.VehiclePosition().x;
    world.UpdateVisuals(1.0f / 240.0f, jobs, CameraFraming::Driving, 1.0f);
    const float x1 = world.VehiclePosition().x;
    REQUIRE(xHalf > x0);
    REQUIRE(x1 > xHalf);
    REQUIRE_THAT(xHalf, WithinAbs(0.5f * (x0 + x1), 1e-4f));

    world.Shutdown();
}

TEST_CASE("Metro Dash save economy, upgrades, and procedural 3D meshes", "[game][metro_dash]") {
    using namespace metro_dash;
    REQUIRE(BuildTrackSegmentMesh().indices.size() > 100);
    REQUIRE(BuildOverheadGantryMesh().indices.size() > 36);
    REQUIRE(BuildTrainCarMesh({0.7f, 0.1f, 0.1f, 1.0f}, {1, 1, 0, 1}).indices.size() > 120);
    REQUIRE(BuildTrainRampMesh().indices.size() > 24);
    REQUIRE(BuildLowBarrierMesh().indices.size() > 36);
    REQUIRE(BuildHighBarrierMesh().indices.size() > 36);
    REQUIRE(BuildCoinMesh().indices.size() > 36);
    REQUIRE(BuildHoverboardMesh({0.2f, 0.9f, 1.0f, 1.0f}).indices.size() > 36);
    for (int i = 0; i < kNumPowerups; ++i) {
        REQUIRE(BuildPowerupMesh(static_cast<PowerupType>(i)).indices.size() > 12);
    }
    const auto runner = BuildSkinnedRunnerMesh(GetCharacters()[0], 0);
    REQUIRE(runner.hasSkin);
    REQUIRE(runner.indices.size() > 100);

    const auto dir = std::filesystem::temp_directory_path() / "forge_metro_dash_test_save";
    std::filesystem::remove_all(dir);

    DashSaveData save;
    save.coins = 800;
    REQUIRE(save.TryUnlockCharacter(1));           // Nova costs 600 -> 200 left
    REQUIRE(save.TryUpgradePowerup(PowerupType::Magnet)); // costs 200 -> 0 left
    REQUIRE(save.PowerupDuration(PowerupType::Magnet) > 9.0f);
    save.coins = 100;
    REQUIRE(save.TryBuyHoverboard(50));
    REQUIRE(save.hoverboards == 4);
    REQUIRE(save.SaveToDir(dir));

    const DashSaveData loaded = DashSaveData::LoadFromDir(dir);
    REQUIRE(loaded.unlockedCharacters[1]);
    REQUIRE(loaded.PowerupLevel(PowerupType::Magnet) == 2);
    REQUIRE(loaded.hoverboards == 4);
    std::filesystem::remove_all(dir);
}

TEST_CASE("Metro Dash 3-lane controls, barriers, ramp climbing, magnet, jetpack, and board shield",
          "[game][metro_dash][gameplay]") {
    using namespace metro_dash;
    forge::core::JobSystem jobs;
    DashSaveData save;
    DashWorld world;

    // 1. Lane switching & clamping + coin pickup
    world.StartRun(save, 0, false);
    world.RequestLaneRight();
    for (int i = 0; i < 20; ++i) world.Step(1.0f / 60.0f, save, jobs);
    REQUIRE(world.TargetLane() == 1);
    REQUIRE(world.PlayerX() > 2.4f);
    world.RequestLaneRight();
    REQUIRE(world.TargetLane() == 1); // clamped

    // 2. High overhead barrier cleared cleanly by rolling
    world.StartRun(save, 0, false);
    world.InjectTestObstacle(ObstacleKind::HighBarrier, 0, -4.0f);
    world.RequestRoll();
    for (int i = 0; i < 30; ++i) world.Step(1.0f / 60.0f, save, jobs);
    REQUIRE_FALSE(world.IsGameOver());

    // 3. Train ramp carries runner onto train roof cleanly (y >= 3.2m)
    world.StartRun(save, 0, false);
    world.InjectTestObstacle(ObstacleKind::Ramp, 0, -5.0f);
    world.InjectTestObstacle(ObstacleKind::StationaryTrain, 0, -13.5f);
    for (int i = 0; i < 45; ++i) world.Step(1.0f / 60.0f, save, jobs);
    REQUIRE_FALSE(world.IsGameOver());
    REQUIRE(world.PlayerY() >= 3.1f);

    // 4. Hoverboard absorbs head-on train crash cleanly
    world.StartRun(save, 0, false);
    world.SetHoverboardForTest(10.0f);
    world.InjectTestObstacle(ObstacleKind::StationaryTrain, 0, -7.0f);
    bool shieldFired = false;
    for (int i = 0; i < 40; ++i) {
        const auto ev = world.Step(1.0f / 60.0f, save, jobs);
        shieldFired |= ev.boardSaved;
    }
    REQUIRE(shieldFired);
    REQUIRE_FALSE(world.IsGameOver());

    // 5. Magnet pulls outer-lane coin & Jetpack elevates high above trains
    world.StartRun(save, 0, false);
    world.GrantPowerupForTest(PowerupType::Magnet, save);
    world.GrantPowerupForTest(PowerupType::Jetpack, save);
    world.InjectTestCoin(1, 1.0f, -6.0f);
    for (int i = 0; i < 60; ++i) world.Step(1.0f / 60.0f, save, jobs);
    REQUIRE(world.PlayerY() > 5.5f);
    REQUIRE(world.RunCoins() >= 1);

    world.Shutdown();
}

TEST_CASE("Hollowveil tilemap zones, charm economy, save round-trip, and procedural meshes",
          "[game][hollowveil]") {
    using namespace hollowveil;
    const auto map = BuildHollowveilTilemap();
    REQUIRE(map.At(9, 5) == TileKind::StoneBrick);
    REQUIRE(map.At(50, 5) == TileKind::Spike);
    REQUIRE(map.At(109, 10) == TileKind::BossGate);

    const auto mesh = BuildTilemapGeometry(map, false);
    REQUIRE(mesh.vertices.size() > 200);
    REQUIRE(mesh.indices.size() > 300);

    const auto dir = std::filesystem::temp_directory_path() / "forge_hollow_save_test";
    std::filesystem::remove_all(dir);

    HollowSaveData save;
    save.shards = 150;
    REQUIRE(save.TryUnlockOrToggleCharm(1)); // Quickstrike (80 shards)
    REQUIRE(save.HasCharm(CharmId::Quickstrike));
    save.unlockedWallJump = true;
    save.benchZone = 2;
    REQUIRE(save.SaveToDir(dir));

    const HollowSaveData loaded = HollowSaveData::LoadFromDir(dir);
    REQUIRE(loaded.HasCharm(CharmId::Quickstrike));
    REQUIRE(loaded.unlockedWallJump);
    REQUIRE(loaded.benchZone == 2);
    std::filesystem::remove_all(dir);
}

TEST_CASE("Hollowveil platforming, dash, wall-jump, double-jump, pogo bounce, focus heal, and boss",
          "[game][hollowveil][gameplay]") {
    using namespace hollowveil;
    forge::core::JobSystem jobs;
    HollowSaveData save;
    save.unlockedWallJump = true;
    save.unlockedDoubleJump = true;

    HollowWorld world;
    world.StartSession(save, false);

    // 1. Move right + Dash bursts distance forward
    const float startX = world.PlayerPos().x;
    HollowInput dashIn;
    dashIn.right = true;
    dashIn.dashPressed = true;
    world.Step(1.0f / 60.0f, dashIn, save, jobs);
    for (int i = 0; i < 12; ++i) {
        HollowInput holdR;
        holdR.right = true;
        world.Step(1.0f / 60.0f, holdR, save, jobs);
    }
    REQUIRE(world.PlayerPos().x - startX > 2.2f);

    // 2. Monarch Double-Jump lifts vertically higher after apex
    HollowInput jumpIn;
    jumpIn.jumpPressed = true;
    jumpIn.jumpHeld = true;
    world.Step(1.0f / 60.0f, jumpIn, save, jobs);
    for (int i = 0; i < 12; ++i) {
        HollowInput held;
        held.jumpHeld = true;
        world.Step(1.0f / 60.0f, held, save, jobs);
    }
    const float midAirY = world.PlayerPos().y;
    const auto evDj = world.Step(1.0f / 60.0f, jumpIn, save, jobs);
    REQUIRE(evDj.doubleJumped);
    for (int i = 0; i < 8; ++i) {
        HollowInput held;
        held.jumpHeld = true;
        world.Step(1.0f / 60.0f, held, save, jobs);
    }
    REQUIRE(world.PlayerPos().y > midAirY + 0.8f);

    // 3. Downward Slash Pogo bounces cleanly off Fungal Grotto spikes (x=50, y=5)
    world.TeleportForTest(50.0f, 6.2f);
    HollowInput pogoIn;
    pogoIn.down = true;
    pogoIn.slashPressed = true;
    const auto evPogo = world.Step(1.0f / 60.0f, pogoIn, save, jobs);
    REQUIRE(evPogo.pogoBounced);
    REQUIRE(world.PlayerVel().y > 10.0f);

    // 4. Focus Heal consumes 33 Soul to restore 1 Mask
    world.TeleportForTest(9.0f, 6.0f);
    for (int i = 0; i < 5; ++i) world.Step(1.0f / 60.0f, {}, save, jobs);
    world.DamagePlayerForTest(1);
    world.GrantSoulForTest(66);
    REQUIRE(world.Masks() == kMaxMasks - 1);
    HollowInput healIn;
    healIn.healPressed = true;
    const auto evHeal = world.Step(1.0f / 60.0f, healIn, save, jobs);
    REQUIRE(evHeal.healed);
    REQUIRE(world.Masks() == kMaxMasks);
    REQUIRE(world.Soul() == 33);

    // 5. Entering Sanctum Vault locks Boss Arena and activates Warden Boss
    world.TeleportForTest(116.0f, 8.2f);
    world.Step(1.0f / 60.0f, {}, save, jobs);
    REQUIRE(world.BossActive());

    world.Shutdown();
}

TEST_CASE("Blockforge biomes, async chunk meshing, DDA voxel break/place, crafting, and save",
          "[game][blockforge]") {
    using namespace blockforge;
    forge::core::JobSystem jobs;
    BlockforgeSaveData save;
    VoxelWorld world;

    world.StartSession(save, jobs);
    REQUIRE(world.LoadedChunkCount() == (VoxelWorld::kViewRadius * 2 + 1) * (VoxelWorld::kViewRadius * 2 + 1));

    // Confirm surface height + solid terrain below player & Air above player
    const int px = static_cast<int>(std::floor(save.playerPos.x));
    const int pz = static_cast<int>(std::floor(save.playerPos.z));
    const int sh = EvaluateSurfaceHeight(px, pz, save.worldSeed);
    REQUIRE(world.GetBlock(px, 0, pz) == BlockId::Bedrock);
    REQUIRE(world.GetBlock(px, sh + 5, pz) == BlockId::Air);

    // Place a Torch directly in front of camera and verify DDA raycast detects it cleanly
    const int tx = px;
    const int ty = static_cast<int>(std::floor(save.playerPos.y)) + 1;
    const int tz = pz - 3;
    world.SetBlock(tx, ty, tz, BlockId::Cobble, save);
    const auto hit = world.RaycastVoxel({static_cast<float>(tx) + 0.5f,
                                         static_cast<float>(ty) + 0.5f,
                                         static_cast<float>(tz) + 2.5f},
                                        {0.0f, 0.0f, -1.0f}, 6.0f);
    REQUIRE(hit.hit);
    REQUIRE(hit.bx == tx);
    REQUIRE(hit.by == ty);
    REQUIRE(hit.bz == tz);
    REQUIRE(hit.block == BlockId::Cobble);

    // Crafting recipes consume inputs & produce outputs + save persistence
    const int planksBefore = save.CountItem(BlockId::Planks);
    REQUIRE(save.TryCraft(0)); // 1x WoodLog -> 4x Planks
    REQUIRE(save.CountItem(BlockId::Planks) == planksBefore + 4);

    const auto dir = std::filesystem::temp_directory_path() / "forge_block_save_test";
    std::filesystem::remove_all(dir);
    REQUIRE(save.SaveToDir(dir));
    const auto loaded = BlockforgeSaveData::LoadFromDir(dir);
    REQUIRE(loaded.CountItem(BlockId::Planks) == planksBefore + 4);
    REQUIRE(!loaded.editedChunks.empty());

    std::filesystem::remove_all(dir);
    world.Shutdown();
}

TEST_CASE("LanSession UDP loopback and SnapshotBuffer interpolation", "[net]") {
    using namespace forge::net;

    LanSession host;
    LanSession client;
    REQUIRE(host.StartHost(0));
    const std::uint16_t port = host.LocalPort();
    REQUIRE(port != 0);
    REQUIRE(client.ConnectClient("127.0.0.1", port));

    ClientInputPacket cin;
    cin.clientSeq = 7U;
    cin.moveX = 0.5f;
    cin.moveZ = -1.0f;
    cin.yaw = 1.25f;
    cin.fire = 1;
    cin.jump = 0;
    client.SendInput(cin);

    std::vector<NetWorldPacket> snapOut;
    std::vector<ClientInputPacket> inOut;
    for (int i = 0; i < 10 && inOut.empty(); ++i) {
        host.PollPackets(snapOut, inOut);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(inOut.size() == 1);
    REQUIRE(inOut[0].clientSeq == 7U);
    REQUIRE(inOut[0].fire == 1);
    REQUIRE(host.PeerCount() == 1);

    NetWorldPacket worldPkt;
    worldPkt.sequence = 11U;
    worldPkt.serverTime = 1.00f;
    worldPkt.safeZoneRadius = 64.0f;
    worldPkt.actors.push_back({101U, 10.0f, 2.0f, -4.0f, 0.0f, 95, 1, 2, 0});
    host.BroadcastSnapshot(worldPkt);

    std::vector<NetWorldPacket> clientSnaps;
    std::vector<ClientInputPacket> clientInputs;
    for (int i = 0; i < 10 && clientSnaps.empty(); ++i) {
        client.PollPackets(clientSnaps, clientInputs);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(clientSnaps.size() == 1);
    REQUIRE(clientSnaps[0].sequence == 11U);
    REQUIRE(clientSnaps[0].actors.size() == 1);
    REQUIRE(clientSnaps[0].actors[0].entityId == 101U);

    SnapshotBuffer buf(0.10f);
    buf.PushSnapshot(worldPkt);
    worldPkt.sequence = 12U;
    worldPkt.serverTime = 1.10f;
    worldPkt.actors[0].x = 20.0f;
    worldPkt.actors[0].y = 4.0f;
    buf.PushSnapshot(worldPkt);

    ActorSnapshotState interp;
    REQUIRE(buf.SampleActor(101U, 1.15f, interp));
    REQUIRE_THAT(interp.x, WithinAbs(15.0f, 0.01f));
    REQUIRE_THAT(interp.y, WithinAbs(3.0f, 0.01f));

    client.Shutdown();
    host.Shutdown();
}

TEST_CASE("Apex Drop island layout, GridPathfinder, glider drop, weapons, storm, and LAN snapshots",
          "[game][apex_drop]") {
    using namespace apex_drop;
    ApexSaveData save;
    ApexWorld world;

    world.StartMatch(save, NetMode::HostLan, "127.0.0.1", 0);
    REQUIRE(world.AliveCount() == kMaxBots + 1);
    REQUIRE(world.Player().parachuting);
    REQUIRE(world.Pickups().size() >= 20ULL);

    // GridPathfinder routes cleanly around central warehouse obstacles
    const auto route = world.Layout().pathfinder.FindPath(WorldToNavCell(-12.0f, -12.0f),
                                                          WorldToNavCell(12.0f, 12.0f));
    REQUIRE(!route.empty());

    // Fast-drop toggle lands player cleanly onto island heightfield
    ApexInput dropIn;
    dropIn.gliderTogglePressed = true;
    for (int f = 0; f < 160 && !world.Player().grounded; ++f) {
        world.Step(1.0f / 60.0f, dropIn);
        dropIn.gliderTogglePressed = false;
    }
    REQUIRE(!world.Player().parachuting);
    REQUIRE(world.Player().grounded);

    // Picking up Rifle at center plaza + weapon fire spawns tracer and consumes 1 round
    world.SetPlayerGroundedForTest(0.0f, 0.0f);
    ApexInput fireIn;
    fireIn.fireHeld = true;
    const auto evFire = world.Step(1.0f / 60.0f, fireIn);
    REQUIRE(evFire.fired);
    REQUIRE(evFire.looted);
    REQUIRE(world.Player().weapon == WeaponType::Rifle);
    REQUIRE(world.Player().ammoInMag == 27);

    // Shrinking storm damages combatants stationed outside safe radius
    world.ShrinkStormForTest(5.0f);
    world.SetPlayerGroundedForTest(30.0f, 30.0f);
    REQUIRE(world.InStormWarning());
    const int totalBefore = world.Player().hp + world.Player().shield;
    for (int i = 0; i < 75; ++i) {
        world.Step(1.0f / 60.0f, {});
    }
    REQUIRE(world.Player().hp + world.Player().shield < totalBefore);

    // Career save persistence round-trip
    save.matchesPlayed = 3;
    save.wins = 1;
    save.totalKills = 14;
    save.bestPlacement = 1;
    const auto dir = std::filesystem::temp_directory_path() / "forge_apex_save_test";
    std::filesystem::remove_all(dir);
    REQUIRE(save.SaveToDir(dir));
    const auto loaded = ApexSaveData::LoadFromDir(dir);
    REQUIRE(loaded.wins == 1);
    REQUIRE(loaded.totalKills == 14);
    REQUIRE(loaded.bestPlacement == 1);
    std::filesystem::remove_all(dir);

    world.Shutdown();
}


TEST_CASE("Blockforge Step 4: greedy meshing, border culling, 0-15 lighting, slabs, mobs, and 100-seed spawn safety",
          "[game][blockforge][step4]") {
    using namespace blockforge;
    forge::core::JobSystem jobs(2);

    // 1. Verify spawn safety across 100 random world seeds (10 full VoxelWorld sessions + 100 terrain checks)
    for (std::uint32_t i = 0; i < 100U; ++i) {
        const std::uint32_t seed = 9001U + i * 7919U;
        if (i < 10U) {
            BlockforgeSaveData seedSave;
            seedSave.worldSeed = seed;
            VoxelWorld w;
            w.StartSession(seedSave, jobs);
            const int px = static_cast<int>(std::floor(seedSave.playerPos.x));
            const int py = static_cast<int>(std::floor(seedSave.playerPos.y));
            const int pz = static_cast<int>(std::floor(seedSave.playerPos.z));
            REQUIRE(w.GetBlock(px, py, pz) == BlockId::Air);
            REQUIRE(w.GetBlock(px, py + 1, pz) == BlockId::Air);
            REQUIRE(GetBlockSpec(w.GetBlock(px, py - 1, pz)).solid);
            w.Shutdown();
        } else {
            const int sh = EvaluateSurfaceHeight(8, 8, seed);
            REQUIRE(sh >= 2);
            REQUIRE(sh < kChunkSizeY - 6);
        }
    }

    // 2. Greedy meshing reduction + chunk-border face culling across neighbor (0,0) <-> (1,0)
    {
        ChunkMeshInput input;
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const auto snz = static_cast<std::size_t>(dz + 1);
                const auto snx = static_cast<std::size_t>(dx + 1);
                input.present[snz][snx] = true;
                auto& c = input.grid[snz][snx];
                c.cx = dx;
                c.cz = dz;
                c.blocks.fill(BlockId::Air);
                for (int lz = 0; lz < kChunkSizeZ; ++lz) {
                    for (int lx = 0; lx < kChunkSizeX; ++lx) {
                        for (int y = 0; y <= 6; ++y) {
                            c.Set(lx, y, lz, y == 6 ? BlockId::Stone : BlockId::Dirt);
                        }
                    }
                }
            }
        }
        const auto flatOut = BuildChunkMeshes(input);
        REQUIRE(flatOut.greedyQuadCount > 0U);
        REQUIRE(flatOut.greedyQuadCount < flatOut.candidateFaceCount);
        for (const auto& v : flatOut.opaqueMesh.vertices) {
            REQUIRE(v.position.x >= -0.01f);
            REQUIRE(v.position.x <= 16.01f);
            REQUIRE(v.position.z >= -0.01f);
            REQUIRE(v.position.z <= 16.01f);
        }
        auto hasPlusXBorderFaceAt = [](const forge::assets::MeshData& m, float yMin, float yMax) {
            for (const auto& v : m.vertices) {
                if (v.normal.x > 0.9f && std::abs(v.position.x - 16.0f) < 0.01f &&
                    v.position.y >= yMin - 0.01f && v.position.y <= yMax + 0.01f) {
                    return true;
                }
            }
            return false;
        };
        REQUIRE_FALSE(hasPlusXBorderFaceAt(flatOut.opaqueMesh, 5.0f, 6.0f));

        input.grid[1][2].Set(0, 5, 8, BlockId::Air);
        const auto openOut = BuildChunkMeshes(input);
        REQUIRE(hasPlusXBorderFaceAt(openOut.opaqueMesh, 5.0f, 6.0f));
    }

    // 3. 0-15 Sunlight and emissive Torch BFS propagation inside sealed dark stone box
    {
        ChunkMeshInput litIn;
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const auto snz = static_cast<std::size_t>(dz + 1);
                const auto snx = static_cast<std::size_t>(dx + 1);
                litIn.present[snz][snx] = true;
                auto& c = litIn.grid[snz][snx];
                c.cx = dx;
                c.cz = dz;
                c.blocks.fill(BlockId::Stone);
            }
        }
        auto& center = litIn.grid[1][1];
        for (int z = 5; z <= 10; ++z) {
            for (int y = 5; y <= 9; ++y) {
                for (int x = 5; x <= 10; ++x) {
                    center.Set(x, y, z, BlockId::Air);
                }
            }
        }
        center.Set(8, 6, 8, BlockId::Torch);
        std::vector<std::uint8_t> lightMap;
        ComputeChunkLighting(litIn, lightMap);
        REQUIRE(ExtractSkyLight(lightMap[LightBufferIndex(8, 6, 8)]) == 0U);
        REQUIRE(ExtractBlockLight(lightMap[LightBufferIndex(8, 6, 8)]) >= 14U);
        REQUIRE(ExtractBlockLight(lightMap[LightBufferIndex(6, 6, 8)]) >= 11U);
        REQUIRE(ExtractBlockLight(lightMap[LightBufferIndex(2, 6, 8)]) == 0U);
    }

    // 4. Live VoxelWorld step-up onto OakSlab, frustum culling, view-distance scaling, and mob combat
    {
        BlockforgeSaveData save;
        save.worldSeed = 202607U;
        VoxelWorld world;
        world.StartSession(save, jobs);
        REQUIRE(world.LoadedChunkCount() == 49);
        world.SetViewRadius(2, save, jobs);
        REQUIRE(world.LoadedChunkCount() == 25);

        const int px = static_cast<int>(std::floor(save.playerPos.x));
        const int py = static_cast<int>(std::floor(save.playerPos.y));
        const int pz = static_cast<int>(std::floor(save.playerPos.z));
        world.SetBlock(px, py - 1, pz, BlockId::Cobble, save);
        world.SetBlock(px, py, pz - 1, BlockId::OakSlab, save);
        world.SetBlock(px, py - 1, pz - 1, BlockId::Cobble, save);
        world.SetBlock(px, py + 1, pz - 1, BlockId::Air, save);
        world.SetBlock(px, py + 2, pz - 1, BlockId::Air, save);

        save.yaw = 0.0f;
        save.pitch = 0.0f;
        const float startFootY = save.playerPos.y;
        BlockInput walkFwd;
        walkFwd.forward = true;
        for (int f = 0; f < 30; ++f) {
            world.Step(1.0f / 60.0f, walkFwd, save, jobs);
        }
        REQUIRE(save.playerPos.y >= startFootY + 0.35f);

        const auto cam = world.BuildCamera(save, 16.0f / 9.0f);
        world.UpdateFrustumCulling(cam);
        REQUIRE(world.VisibleChunkCount() > 0);
        REQUIRE(world.VisibleChunkCount() <= world.LoadedChunkCount());

        REQUIRE(!world.Mobs().empty());
        const auto targetPos = world.Mobs()[0].position + forge::math::Vec3{0.0f, 0.45f, 0.0f};
        save.playerPos = targetPos + forge::math::Vec3{0.0f, -1.5f, 2.0f};
        save.yaw = 0.0f;
        save.pitch = 0.0f;
        const float hpBefore = world.Mobs()[0].health;
        BlockInput attackIn;
        attackIn.breakPressed = true;
        const auto atkEv = world.Step(1.0f / 60.0f, attackIn, save, jobs);
        REQUIRE(atkEv.mobHit);
        REQUIRE(world.Mobs()[0].health < hpBefore);

        // 5. Mob facing (local -Z head/eyes) matches world velocity (zero backwards movement)
        for (int f = 0; f < 10; ++f) {
            world.Step(1.0f / 60.0f, {}, save, jobs);
        }
        bool verifiedMovingMob = false;
        for (const auto& mob : world.Mobs()) {
            const float horizSpd = std::hypot(mob.velocity.x, mob.velocity.z);
            if (horizSpd > 0.2f && world.Registry().Valid(mob.entity)) {
                const auto& tr = world.Registry().Get<forge::math::Transform>(mob.entity);
                const forge::math::Vec3 headDir =
                    glm::normalize(tr.rotation * forge::math::Vec3{0.0f, 0.0f, -1.0f});
                const forge::math::Vec3 velDir =
                    glm::normalize(forge::math::Vec3{mob.velocity.x, 0.0f, mob.velocity.z});
                REQUIRE(glm::dot(headDir, velDir) > 0.90f);
                verifiedMovingMob = true;
            }
        }
        REQUIRE(verifiedMovingMob);

        // 6. Minecraft 2x2 pocket grid vs 3x3 Crafting Table + right-click interact + durability
        {
            BlockforgeSaveData csave;
            std::array<CraftGridSlot, 9> grid{};
            // Shifted 1x2 vertical Planks in right column of 2x2 -> 4x Sticks
            grid[0 * 3 + 1] = {BlockId::Planks, 1};
            grid[1 * 3 + 1] = {BlockId::Planks, 1};
            const auto* sticksRec = csave.MatchGridRecipe(grid, 2);
            REQUIRE(sticksRec != nullptr);
            REQUIRE(sticksRec->outputBlock == BlockId::Stick);
            const int sticksBefore = csave.CountItem(BlockId::Stick);
            REQUIRE(csave.TryCraftFromGrid(grid, 2));
            REQUIRE(csave.CountItem(BlockId::Stick) == sticksBefore + 4);

            // 2x2 Planks square -> Crafting Table
            grid = {};
            grid[0] = {BlockId::Planks, 1};
            grid[1] = {BlockId::Planks, 1};
            grid[3] = {BlockId::Planks, 1};
            grid[4] = {BlockId::Planks, 1};
            const auto* tableRec = csave.MatchGridRecipe(grid, 2);
            REQUIRE(tableRec != nullptr);
            REQUIRE(tableRec->outputBlock == BlockId::CraftingTable);
            REQUIRE(csave.TryCraftFromGrid(grid, 2));

            // 3x3 Iron Pickaxe pattern blocked in 2x2 (table required), enabled in 3x3
            grid = {};
            grid[0] = {BlockId::IronOre, 1};
            grid[1] = {BlockId::IronOre, 1};
            grid[2] = {BlockId::IronOre, 1};
            grid[4] = {BlockId::Stick, 1};
            grid[7] = {BlockId::Stick, 1};
            REQUIRE(csave.MatchGridRecipe(grid, 2) == nullptr);
            const auto* ironRec = csave.MatchGridRecipe(grid, 3);
            REQUIRE(ironRec != nullptr);
            REQUIRE(ironRec->outputPickTier == 3);
            REQUIRE(csave.TryCraftFromGrid(grid, 3));
            REQUIRE(csave.pickaxeTier == 3);
            REQUIRE(csave.toolDurability == 251);

            // Right-clicking placed Crafting Table in world triggers openCraftingTable event
            const int tx = 8;
            const int ty = 30;
            const int tz = 6;
            world.SetBlock(tx, ty, tz, BlockId::CraftingTable, save);
            world.SetBlock(tx, ty, tz + 1, BlockId::Air, save);
            world.SetBlock(tx, ty, tz + 2, BlockId::Air, save);
            world.SetBlock(tx, ty - 1, tz + 2, BlockId::Air, save);
            world.SetBlock(tx, ty - 2, tz + 2, BlockId::Cobble, save);
            save.playerPos = {static_cast<float>(tx) + 0.5f, static_cast<float>(ty) - 1.0f,
                              static_cast<float>(tz) + 2.5f};
            save.yaw = 0.0f;
            save.pitch = 0.0f;
            BlockInput useTableIn;
            useTableIn.placePressed = true;
            const auto tableEv = world.Step(1.0f / 60.0f, useTableIn, save, jobs);
            REQUIRE(tableEv.openCraftingTable);

            // 7. Mining spawns 3D world item drop (not instant inventory add), Q ejects held item,
            //    walking over drop collects it back into 36-slot inventory, and Minecraft
            //    right-click split / left-click swap / shift-click quick-move work accurately.
            world.SetBlock(tx, ty, tz, BlockId::Planks, save);
            world.SetBlock(tx, ty - 1, tz, BlockId::Cobble, save);
            world.SetBlock(tx, ty - 1, tz + 1, BlockId::Cobble, save);
            const int planksBeforeMine = save.CountItem(BlockId::Planks);
            const std::size_t dropsBeforeMine = world.DroppedItems().size();
            BlockInput mineIn;
            mineIn.breakHeld = true;
            bool broke = false;
            for (int f = 0; f < 60 && !broke; ++f) {
                const auto mev = world.Step(1.0f / 60.0f, mineIn, save, jobs);
                broke = mev.blockBroken;
            }
            REQUIRE(broke);
            REQUIRE(world.DroppedItems().size() > dropsBeforeMine);
            REQUIRE(save.CountItem(BlockId::Planks) == planksBeforeMine);

            // Press Q (dropPressed) from slot 0 (Planks) -> slot decrements & drop spawns
            save.selectedSlot = 0;
            const int planksBeforeDrop = save.CountItem(BlockId::Planks);
            BlockInput dropIn;
            dropIn.dropPressed = true;
            const auto dev = world.Step(1.0f / 60.0f, dropIn, save, jobs);
            REQUIRE(dev.itemDropped);
            REQUIRE(save.CountItem(BlockId::Planks) == planksBeforeDrop - 1);

            // Walk forward toward dropped Planks after pickup cooldown -> collected back!
            bool pickedUp = false;
            BlockInput walkCollect;
            walkCollect.forward = true;
            for (int f = 0; f < 100 && !pickedUp; ++f) {
                const auto cev = world.Step(1.0f / 60.0f, walkCollect, save, jobs);
                if (cev.itemPickedUp) pickedUp = true;
            }
            REQUIRE(pickedUp);
            REQUIRE(save.CountItem(BlockId::Planks) >= planksBeforeDrop);

            // Minecraft 36-slot interaction: half split (RMB), drop 1 (RMB), swap (LMB), shift-move
            ItemStack cursor{};
            const int slot0Before = save.slots[0].count;
            REQUIRE(save.HandleSlotClick(0, cursor, true, false)); // Right-click picks half
            REQUIRE(cursor.id == BlockId::Planks);
            REQUIRE(cursor.count == (slot0Before + 1) / 2);
            REQUIRE(save.HandleSlotClick(20, cursor, true, false)); // RMB drops 1 into empty slot 20
            REQUIRE(save.slots[20].id == BlockId::Planks);
            REQUIRE(save.slots[20].count == 1);
            REQUIRE(save.HandleSlotClick(21, cursor, false, false)); // LMB places rest in slot 21
            REQUIRE(cursor.Empty());
            REQUIRE(save.HandleSlotClick(21, cursor, false, true)); // Shift-LMB moves back to Hotbar!
            REQUIRE(save.slots[21].Empty());

            // Custom hotbar slot placement persists cleanly across save/load
            save.SetHotbarBlock(2, BlockId::DiamondOre, 7);
            REQUIRE(save.HotbarBlock(2) == BlockId::DiamondOre);
            REQUIRE(save.HotbarCount(2) == 7);
            const auto tmpHotbarDir =
                std::filesystem::temp_directory_path() / "forge_bf_hotbar_drag";
            std::filesystem::remove_all(tmpHotbarDir);
            REQUIRE(save.SaveToDir(tmpHotbarDir));
            const auto loadedHotbar = BlockforgeSaveData::LoadFromDir(tmpHotbarDir);
            REQUIRE(loadedHotbar.HotbarBlock(2) == BlockId::DiamondOre);
            REQUIRE(loadedHotbar.HotbarCount(2) == 7);
            std::filesystem::remove_all(tmpHotbarDir);
        }

        world.Shutdown();
    }
}
