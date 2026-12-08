# Shared Engine Input, Controls & Camera Feel Specification (Step 3)

Built once in `forge_platform`, `forge_physics`, and `forge_gameplay` for use across all games (*Blockforge*, *Apex Drop*, *Metro Dash*, *Hollowveil*, *Peak Climber*) and Editor tooling.

---

## 1. Platform Input & Cursor Capture (`forge_platform`)
- **Relative Mouse Lock**: [Window.hpp](file:///d:/dev/GameEngine/engine/platform/include/forge/platform/Window.hpp) / [Window.cpp](file:///d:/dev/GameEngine/engine/platform/src/Window.cpp) expose `SetRelativeMouseMode(bool)` / `IsRelativeMouseMode()` backed by `SDL_SetWindowRelativeMouseMode`, flushing transition deltas on lock engage so camera angles never snap, plus `HasFocus()`.
- **Raw Unaccelerated Mouse Deltas**: `SDL_EVENT_MOUSE_MOTION` feeds both cursor position and raw `xrel` / `yrel` into `InputState::AddRawMouseDelta(dx, dy)` ([Input.hpp](file:///d:/dev/GameEngine/engine/platform/include/forge/platform/Input.hpp)).
- **SDL3 Gamepad Polling**: Hot-plug connection tracking (`SDL_EVENT_GAMEPAD_ADDED` / `REMOVED`), 15 buttons (`GamepadButton::South..DpadRight`), and 6 normalized axes (`LeftX/Y`, `RightX/Y`, `LeftTrigger`, `RightTrigger`).
- **Multi-Touch History**: Each active `TouchPoint` tracks `id`, `x`, `y`, `startX`, `startY`, `prevX`, `prevY` across frames cleanly.

---

## 2. Action Mapping, Curves, Look & Multi-Touch (`forge_gameplay::InputMapper`)
- **Rebindable Bindings** ([InputMapping.hpp](file:///d:/dev/GameEngine/engine/gameplay/include/forge/gameplay/InputMapping.hpp)): Bind keyboard (`KeyCode`), mouse (`MouseButton`), gamepad (`GamepadButton`), and triggers (`GamepadAxis`) per action; supports live single-key rebinding (`RebindPrimaryKey`) and JSON persistence (`SerializeBindingsJson` / `DeserializeBindingsJson`).
- **Gamepad Dead Zones & Response Curves**: `ApplyStickDeadZoneAndCurve(raw, DeadZoneConfig)` computes radial dead zone clipping (`innerRadial = 0.15`, `outerThreshold = 0.95`), rescales `[0..1]`, and shapes magnitude via `pow(norm, 1.65)` so fine crosshair adjustments remain smooth while full stick reaches max speed.
- **Look Controller (`LookController`)**:
  - Zero-acceleration linear mouse scaling (`0.0024 * mouseSensitivity` rad/px) with optional `invertY`, clamped pitch (`[-1.48, +1.48]` rad), and optional smoothing (`smoothing == 0` is 100% immediate raw input).
- **Multi-Touch (`VirtualTouchController`)**:
  - Independent `moveFingerId` (left screen zone `x <= 0.46`, optional floating thumbstick center, `radius = 0.10`, `deadZone = 0.12`) and `lookFingerId` (right zone `x > 0.46`) while respecting HUD button exclusion rectangles (`blockedNormRects`).
  - Runner swipe detector (`swipeThresholdNorm = 0.042`) pushes directional swipes (`Left`/`Right`/`Up`/`Down`) into a `0.16 s` buffered queue and re-anchors immediately after cooldown (`0.055 s`) so consecutive lane switches / jumps register without finger lift.
  - General `InputBuffer` buffers arbitrary actions (`Jump`, `Slash`, `Dash`) up to landing windows.

---

## 3. Character Controller & Fixed-Timestep Interpolation (`forge_gameplay` & `forge_physics`)
- **Fixed-Timestep Accumulator (`FixedTimestepLoop`)** ([CharacterMotor.hpp](file:///d:/dev/GameEngine/engine/gameplay/include/forge/gameplay/CharacterMotor.hpp)): Clamps frame delta `<= 0.10 s`, executes `fixedDt` physics steps up to `maxSubsteps = 5`, and exposes normalized `Alpha()` (`RenderPosition(alpha)`) for tear-free motion at any display refresh rate.
- **`CharacterMotor`**: Ground acceleration/deceleration, air control multiplier, `coyoteTimeSec`, `jumpBufferSec`, optional variable jump cut, automatic stair/slab step-up (`stepHeight`), steep-slope tangent sliding (`maxSlopeDeg`), and zero-stick wall slide (both AABB sweep and arbitrary raycast queries).
- **Jolt `CharacterController3DComponent`** ([Physics3D.hpp](file:///d:/dev/GameEngine/engine/physics/include/forge/physics/Physics3D.hpp) / [Physics3D.cpp](file:///d:/dev/GameEngine/engine/physics/src/Physics3D.cpp)): Upgraded to matching `acceleration`, `deceleration`, `airControl`, `coyoteTimeSec`, `jumpBufferSec`, and `maxSlopeDeg` slope check.

---

## 4. Camera Suite (`GameCameras.hpp`) & Settings UI (`GameSettings.hpp`, `UiToolkit.hpp`)
- **`FirstPersonCamera`**: Configurable `baseFovDeg` (default `70°`), sprint FOV kick, aim FOV scale, and optional ground-gated `headBobEnabled`.
- **`ThirdPersonCamera`**: Smooth target pivot tracking, **ray-probed wall collision avoidance** (`collisionSkin = 0.24 m`, immediate pull-in + smooth recovery), `ToggleShoulderSwap()`, and **aim-zoom** (`armLength -> aimArmLength`, `70° -> 50°`).
- **`RunnerCamera`**: Independently damped horizontal lane follow (`laneFollowSpeed`) and jump height damping (`heightFollowSpeed`) with speed FOV expansion.
- **`GameSettings` + `UiToolkit::DrawSettingsMenu`**: Shared settings serialization + dark-glass UI menu ([settings_menu.png](file:///d:/dev/GameEngine/docs/evidence/controls/settings_menu.png)) covering Mouse/Touch Sensitivity, Invert Y, FOV (`55°–105°`), Quality (`Low / Medium / High`), Brightness, Volumes, Head Bob, and live interactive keybind capture.
