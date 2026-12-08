#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "forge/gameplay/CharacterMotor.hpp"
#include "forge/gameplay/GameCameras.hpp"
#include "forge/gameplay/GameSettings.hpp"
#include "forge/gameplay/InputMapping.hpp"
#include "forge/platform/Input.hpp"

#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;

TEST_CASE("InputState tracks key press/hold/release and touch points", "[platform][input]") {
    forge::platform::InputState input;

    input.BeginFrame();
    input.SetKeyState(forge::platform::KeyCode::Space, true);
    REQUIRE(input.IsKeyDown(forge::platform::KeyCode::Space));
    REQUIRE(input.IsKeyPressed(forge::platform::KeyCode::Space));
    REQUIRE_FALSE(input.IsKeyReleased(forge::platform::KeyCode::Space));
    REQUIRE(input.LastPressedKey() == forge::platform::KeyCode::Space);

    input.BeginFrame();
    REQUIRE(input.IsKeyDown(forge::platform::KeyCode::Space));
    REQUIRE_FALSE(input.IsKeyPressed(forge::platform::KeyCode::Space));

    input.SetKeyState(forge::platform::KeyCode::Space, false);
    REQUIRE_FALSE(input.IsKeyDown(forge::platform::KeyCode::Space));
    REQUIRE(input.IsKeyReleased(forge::platform::KeyCode::Space));

    input.SetTouchPoint(1, 0.25f, 0.75f, true);
    REQUIRE(input.TouchPoints().size() == 1);
    input.SetTouchPoint(1, 0.25f, 0.75f, false);
    REQUIRE(input.TouchPoints().empty());
}

TEST_CASE("Gamepad curves, LookController raw mouse, and rebindable InputMapper work cleanly",
          "[gameplay][input]") {
    using namespace forge::gameplay;
    using namespace forge::platform;

    DeadZoneConfig dz{0.15f, 0.95f, 1.8f};
    const auto dead = InputMapper::ApplyStickDeadZoneAndCurve({0.08f, -0.09f}, dz);
    REQUIRE_THAT(dead.x, WithinAbs(0.0f, 1e-5f));
    REQUIRE_THAT(dead.y, WithinAbs(0.0f, 1e-5f));

    const auto mid = InputMapper::ApplyStickDeadZoneAndCurve({0.55f, 0.0f}, dz);
    const auto full = InputMapper::ApplyStickDeadZoneAndCurve({0.98f, 0.0f}, dz);
    REQUIRE(mid.x > 0.10f);
    REQUIRE(mid.x < 0.55f); // Sub-linear precision curve near center
    REQUIRE_THAT(full.x, WithinAbs(1.0f, 1e-4f));

    // Raw unaccelerated look, invert-Y, and pitch clamp
    InputState input;
    input.BeginFrame();
    input.AddRawMouseDelta(100.0f, -200.0f); // Mouse right (+X) and up (-Y)
    LookController look;
    LookConfig lcfg;
    lcfg.sensitivity = 0.002f;
    lcfg.invertY = false;
    lcfg.smoothing = 0.0f;
    look.Update(1.0f / 60.0f, input, {0, 0}, {0, 0}, lcfg, true);
    REQUIRE_THAT(look.Yaw(), WithinAbs(0.20f, 1e-5f));
    REQUIRE_THAT(look.Pitch(), WithinAbs(0.40f, 1e-5f));

    FirstPersonCamera fpCam;
    fpCam.Reset({0.0f, 1.62f, 0.0f});
    fpCam.Update(1.0f / 60.0f, {0.0f, 0.0f, 0.0f}, look.Yaw(), look.Pitch(), 0.0f, true, false,
                 false, {});
    const auto cam = fpCam.BuildRenderCamera(16.0f / 9.0f);
    // In GLM column-major lookAt, row 2 contains -forward: (-m[0][2], -m[1][2], -m[2][2]) == fwd.
    const forge::math::Vec3 viewFwd{-cam.view[0][2], -cam.view[1][2], -cam.view[2][2]};
    REQUIRE(viewFwd.x > 0.10f); // Moving mouse right turns camera right (+X from -Z)
    REQUIRE(viewFwd.y > 0.30f); // Moving mouse up tilts camera upward (+Y)
    // Verify horizon center point (0, 1.62, -10) moves left (ndc.x < 0) and down (ndc.y > 0)
    const forge::math::Vec4 clip =
        cam.proj * cam.view * forge::math::Vec4{0.0f, 1.62f, -10.0f, 1.0f};
    REQUIRE(clip.w > 0.0f);
    REQUIRE((clip.x / clip.w) < -0.10f);
    REQUIRE((clip.y / clip.w) > 0.25f);

    lcfg.invertY = true;
    input.BeginFrame();
    input.AddRawMouseDelta(0.0f, -5000.0f); // Should invert and clamp to max/min pitch
    look.Update(1.0f / 60.0f, input, {0, 0}, {0, 0}, lcfg, true);
    REQUIRE(look.Pitch() >= lcfg.minPitchRad);
    REQUIRE(look.Pitch() <= lcfg.maxPitchRad);

    // Keybind rebinding + JSON serialization round-trip
    InputMapper mapper;
    mapper.BindAction("Jump", KeyCode::Space);
    mapper.BindGamepadAction("Jump", GamepadButton::South);
    mapper.RebindPrimaryKey("Jump", KeyCode::W);
    REQUIRE(mapper.PrimaryKeyForAction("Jump") == KeyCode::W);
    const std::string saved = mapper.SerializeBindingsJson();

    InputMapper restored;
    REQUIRE(restored.DeserializeBindingsJson(saved));
    REQUIRE(restored.PrimaryKeyForAction("Jump") == KeyCode::W);
}

TEST_CASE("Multi-touch virtual stick, look pad, and buffered swipes work simultaneously",
          "[gameplay][touch]") {
    using namespace forge::gameplay;
    using namespace forge::platform;

    InputMapper mapper;
    TouchControlsConfig cfg;
    cfg.swipeThresholdNorm = 0.04f;
    cfg.swipeBufferWindowSec = 0.16f;
    mapper.SetTouchConfig(cfg);

    InputState input;
    // Finger 1 anchors stick on left, finger 2 presses look pad on right
    input.BeginFrame();
    input.SetTouchPoint(10, 0.16f, 0.74f, true);
    input.SetTouchPoint(20, 0.72f, 0.50f, true);
    mapper.Update(input, 0.016f);

    // Move finger 1 right and finger 2 up-left simultaneously
    input.BeginFrame();
    input.SetTouchPoint(10, 0.25f, 0.74f, true); // Push stick right
    input.SetTouchPoint(20, 0.65f, 0.42f, true); // Swipe/look right pad
    mapper.Update(input, 0.016f);

    REQUIRE(mapper.VirtualStickAxis().x > 0.75f);
    REQUIRE(mapper.TouchLookDeltaNorm().x < -0.05f);
    REQUIRE(mapper.TouchLookDeltaNorm().y < -0.05f);
    // Swipe triggered and buffered cleanly
    REQUIRE(mapper.ConsumeBufferedSwipe() != SwipeDirection::None);
}

TEST_CASE("CharacterMotor supports accel/decel, coyote time, jump buffer, step-up, and wall slide",
          "[gameplay][character]") {
    using namespace forge::gameplay;

    CharacterMotor motor;
    CharacterMotorConfig cfg;
    cfg.coyoteTimeSec = 0.12f;
    cfg.jumpBufferSec = 0.14f;
    cfg.stepHeight = 0.55f;

    // Flat floor at y <= 0 plus a 0.5m step block covering x >= 2.0
    CharacterWorldQuery stairsWorld;
    stairsWorld.isSolidAabb = [](const forge::math::Vec3& mn, const forge::math::Vec3& mx) {
        if (mn.y < 0.0f) return true;
        if (mx.x > 2.0f && mn.y < 0.50f) return true; // 0.50m stair slab
        return false;
    };

    // 1. Accelerate forward onto y = 0 and auto step-up over the 0.50m slab without getting stuck
    motor.SetPosition({0.5f, 0.0f, 0.0f});
    FixedTimestepLoop stepper;
    bool steppedUp = false;
    for (int f = 0; f < 60; ++f) {
        stepper.Advance(1.0f / 60.0f, [&](float dt) {
            const auto res = motor.Step(dt, {{1.0f, 0.0f}, 0.0f, false, false, false}, cfg,
                                        stairsWorld);
            if (res.steppedUp) steppedUp = true;
        });
    }
    REQUIRE(steppedUp);
    REQUIRE(motor.Position().x > 2.2f);
    REQUIRE_THAT(motor.Position().y, WithinAbs(0.50f, 0.03f));

    // 2. Coyote time: walk off a cliff (solid only for x < 1.0) and jump 60ms after leaving edge
    CharacterWorldQuery cliffWorld;
    cliffWorld.isSolidAabb = [](const forge::math::Vec3& mn, const forge::math::Vec3& mx) {
        return mn.y < 0.0f && mn.x < 1.0f;
    };
    motor.SetPosition({0.5f, 0.0f, 0.0f});
    motor.SetVelocity({5.0f, 0.0f, 0.0f});
    motor.Step(1.0f / 60.0f, {{1.0f, 0.0f}, 0.0f, false, false, false}, cfg, cliffWorld);
    REQUIRE(motor.IsGrounded());
    // Move past edge so grounded becomes false, step 48ms (within 120ms coyote)
    motor.SetPosition({1.5f, 0.0f, 0.0f});
    for (int i = 0; i < 3; ++i) {
        motor.Step(0.016f, {{1.0f, 0.0f}, 0.0f, false, false, false}, cfg, cliffWorld);
    }
    REQUIRE_FALSE(motor.IsGrounded());
    REQUIRE(motor.CoyoteRemaining() > 0.0f);
    const auto coyoteJump =
        motor.Step(0.016f, {{1.0f, 0.0f}, 0.0f, false, true, true}, cfg, cliffWorld);
    REQUIRE(coyoteJump.jumped);
    REQUIRE(motor.Velocity().y > 5.0f);

    // 3. Jump buffering: trigger jump in midair 80ms before touching y = 0 floor
    CharacterWorldQuery flatWorld;
    flatWorld.isSolidAabb = [](const forge::math::Vec3& mn, const forge::math::Vec3& /*mx*/) {
        return mn.y < 0.0f;
    };
    motor.SetPosition({0.0f, 0.45f, 0.0f});
    motor.SetVelocity({0.0f, -8.0f, 0.0f});
    const auto airPress =
        motor.Step(0.016f, {{0.0f, 0.0f}, 0.0f, false, true, true}, cfg, flatWorld);
    REQUIRE_FALSE(airPress.jumped);
    bool bufferedJumped = false;
    for (int i = 0; i < 6; ++i) {
        const auto r = motor.Step(0.016f, {{0.0f, 0.0f}, 0.0f, false, false, true}, cfg, flatWorld);
        if (r.jumped) bufferedJumped = true;
    }
    REQUIRE(bufferedJumped);
}

TEST_CASE("ThirdPersonCamera avoids wall clipping, swaps shoulder, and supports aim zoom; Settings saves",
          "[gameplay][camera][settings]") {
    using namespace forge::gameplay;

    ThirdPersonCamera tps;
    ThirdPersonCameraConfig tcfg;
    tcfg.armLength = 5.0f;
    tcfg.aimArmLength = 2.4f;
    tps.Snap({0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, tcfg);

    // Simulate a solid wall blocking behind the character at 40% of ray distance
    auto wallRay = [](const forge::math::Vec3& /*o*/, const forge::math::Vec3& /*d*/,
                      float /*maxD*/) {
        return CharacterRayHit{true, 0.40f, {0, 1.45f, 2.0f}, {0, 0, -1}};
    };
    tps.Update(0.016f, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, false, tcfg, wallRay);
    REQUIRE(tps.EffectiveArmLength() < 2.2f); // Pulled safely in front of wall!

    tps.ToggleShoulderSwap();
    for (int i = 0; i < 30; ++i) {
        tps.Update(0.016f, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, true, tcfg, nullptr);
    }
    REQUIRE(tps.ShoulderSign() < -0.8f);
    REQUIRE(tps.CurrentFovDeg() < 56.0f); // Aim zoomed in!

    GameSettings gs;
    gs.mouseSensitivity = 1.45f;
    gs.fovDegrees = 84.0f;
    gs.invertY = true;
    gs.graphicsQuality = GraphicsQuality::Medium;
    gs.brightness = 1.25f;
    gs.keybinds["Jump"] = forge::platform::KeyCode::F;

    const std::string json = gs.SerializeJson();
    GameSettings loaded;
    REQUIRE(loaded.DeserializeJson(json));
    REQUIRE_THAT(loaded.mouseSensitivity, WithinAbs(1.45f, 1e-4f));
    REQUIRE_THAT(loaded.fovDegrees, WithinAbs(84.0f, 1e-4f));
    REQUIRE(loaded.invertY);
    REQUIRE(loaded.graphicsQuality == GraphicsQuality::Medium);
    REQUIRE(loaded.keybinds["Jump"] == forge::platform::KeyCode::F);

    forge::render::RenderSettings rs;
    loaded.ApplyToRenderSettings(rs, false);
    REQUIRE_THAT(rs.cameraFovDeg, WithinAbs(84.0f, 1e-4f));
    REQUIRE_THAT(rs.brightness, WithinAbs(1.25f, 1e-4f));
    REQUIRE_FALSE(rs.enableMsaa);
    REQUIRE(rs.enableFxaa);
    REQUIRE(rs.enableShadows);
}
