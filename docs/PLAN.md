# Forge Engine — Milestone Plan, Performance Budgets & Risk Register

## 1. Milestone Plan & Strict Exit Criteria

Every phase ends with:
1. A runnable **demo**
2. **All unit & integration tests passing** (`-Wall -Wextra -Werror`, zero sanitizer errors)
3. **`docs/PROGRESS.md` updated**

### Phase 0 — Plan (Current)
- **Deliverables**: `docs/ARCHITECTURE.md`, `docs/PLAN.md`, `docs/CONTRIBUTING.md`, `docs/PROGRESS.md`, `docs/ADR/0001..0005`, `THIRD_PARTY.md`.
- **Exit Criteria**: Plan reviewed and approved by user before any engine code is written.

### Phase 1 — Foundation
- **Scope**:
  - CMake + `CMakePresets.json` (Windows, Linux, macOS, Android) + `vcpkg.json` + `.clang-format` + `.clang-tidy` + GitHub Actions CI.
  - `forge_platform`: SDL3 window, input (KB/mouse/gamepad/touch), VFS, dynamic library loader, crash handler.
  - `forge_core`: Math (`glm` wrapper), `spdlog` file+console logging, linear/pool allocators, job system (`ParallelFor`), `EnTT` ECS wrapper, profiler scopes.
  - Minimal Vulkan 1.3 + GLES3 swapchain/triangle bootstrapper.
- **Demo**: Colored rotating triangle on Windows/Linux/macOS/Android with live FPS & job-system stress test logged.
- **Exit Criteria**: Unit tests for math, allocators, job system, and ECS pass; CI builds Windows/Linux/macOS/Android APK with zero warnings; ASan+UBSan clean on Linux.

### Phase 2 — Rendering & Assets
- **Scope**:
  - `forge_rhi`: Full Vulkan 1.3 backend (VMA, dynamic rendering, descriptors, staging uploads, fences) + MoltenVK + OpenGL ES 3.0 fallback.
  - `forge_assets`: `cgltf`, `stb_image`, `stb_truetype`, async resource manager, cooked binary formats.
  - `forge_render`: Forward+ PBR, CSM shadow maps, GPU skeletal skinning, instancing, bloom + ACES tone mapping + FXAA, 2D sprite batcher, tilemap renderer, UI quad renderer, debug draw.
  - Scene/prefab versioned JSON + binary serialization.
- **Demo**: 3D PBR helmet/character scene with directional shadow + point lights + post-processing, plus a 2D sprite/tilemap overlay.
- **Exit Criteria**: Headless golden-image tests pass for PBR, shadows, and 2D batcher; scene round-trip serialization tests pass.

### Phase 3 — Gameplay Systems
- **Scope**:
  - `forge_physics`: JoltPhysics (3D) & Box2D v3 (2D) integrated with ECS `FixedUpdate`.
  - `forge_audio`: `miniaudio` 2D/3D spatial mixer + streaming.
  - `forge_gameplay`: 2D/3D animation state machines, particles, 2D A* + 3D Recast/Detour navmesh, UI toolkit (anchors, buttons, virtual touch stick), input mapping, save system, localization.
  - `forge_scripting`: C++ hot-reloadable game module DLL/SO + optional Lua (`sol2`).
- **Demo**: Interactive 3D & 2D physics sandbox with spatial audio, particles, UI HUD, and hot-reloaded C++ gameplay tweak.
- **Exit Criteria**: Physics, save/load, localization, input mapping, and hot-reload unit/integration tests pass.

### Phase 4 — Standalone Editor
- **Scope**:
  - `forge_editor` (links `forge_engine`; runtime has zero editor dependency).
  - Dear ImGui docking shell: Scene Hierarchy, Component Inspector, Asset Browser, 2D/3D Viewport with ImGuizmo, Play-In-Editor (PIE), Undo/Redo command stack, Prefab Editor, Tilemap Editor, Frame Profiler panel, One-Click Export (Win/Linux/macOS/Android).
- **Demo**: Open a scene in `forge_editor`, place/move entities with gizmos, edit a tilemap, hit Play-In-Editor, undo/redo changes, and export a standalone game build.
- **Exit Criteria**: Editor builds cleanly on desktop; undo/redo & export pipeline tests pass; runtime binary confirmed free of ImGui/editor symbols.

### Phase 5 — The Five Original Games (Easiest → Hardest)
Each game follows a **Design Doc → Vertical Slice (playable core loop) → Full Feature Release** cadence with menus, settings, save/load, audio, and captured frame-time profile:
1. **Game 1: *Peak Climber*** (2D physics hill-climbing driving, *Hill Climb Racing* style) — Box2D wheel joints, procedural terrain chunks, fuel/coin pickups, vehicle upgrades, garage & stages.
2. **Game 2: *Metro Dash*** (3D endless runner, *Subway Surfers* style) — 3-lane track streaming, swipe/touch & keyboard controls, jump/roll/lane-switch, trains/barriers, coins, magnet/jetpack/multiplier power-ups, shop.
3. **Game 3: *Hollowveil*** (2D metroidvania action-platformer, *Hollow Knight* style) — Tilemap interconnected rooms, tight platforming (dash, wall-jump, double-jump, pogo-slash), enemy AI, boss fight, charms/upgrades, save benches, atmospheric lighting.
4. **Game 4: *Blockforge*** (Voxel sandbox, *Minecraft* style) — Infinite chunked terrain (Simplex/Perlin biomes), greedy/culled meshing, async chunk worker threads, block place/break, inventory & crafting, day/night cycle, region save/load.
5. **Game 5: *Apex Drop*** (3D third-person battle-royale shooter, *Free Fire* style) — Island map, loot/weapons/armor, shrinking safe zone, Recast/Detour AI bots (single-player first), then `forge_net` LAN/online multiplayer with snapshot interpolation & prediction.

### Phase 6 — Hardening & Release
- **Scope**: Frame-time profiling & optimization, ASan/LeakSanitizer 30-minute soak tests per game, Doxygen API doc generation, packaging (Windows installer/ZIP, Linux AppImage, macOS `.dmg`, Android `.apk` + `.aab`), release notes.
- **Exit Criteria**: 60 FPS budget verified on target hardware/profiles; zero leaks in soak tests; all packages built and smoke-tested.

---

## 2. Performance Budgets

Target: **60 FPS (16.67 ms total frame budget)** on mid-range Android (e.g., Snapdragon 7 Gen / Adreno 642L class, 1080p or 720p scaled) for Games 2–5 (and trivially 60–120 FPS on desktop).

| Subsystem | Budget (ms / frame) | Notes |
|---|---|---|
| Input + Platform Events | 0.3 ms | SDL3 poll + input action mapping |
| Gameplay + Scripting + AI | 2.5 ms | ECS updates, bot AI / chunk tick |
| Physics (`FixedUpdate`) | 2.0 ms | Jolt / Box2D step (capped substeps) |
| Audio | 0.3 ms | Runs on dedicated miniaudio thread; 0.3 ms main-thread spatial sync |
| Render Prepare & Culling | 2.0 ms | Frustum culling, draw-list sort, uniform upload |
| GPU Frame Time | 8.5 ms | Forward+ PBR + 1–2 shadow cascades (mobile) + post-process |
| **Headroom / Margin** | **1.07 ms** | Prevents thermal throttling frame drops |

---

## 3. Risk Register

| ID | Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|---|
| R1 | **Local environment lacks `vcpkg`, `cmake` in PATH, macOS hardware, and Android SDK/device** | High (Confirmed) | Medium | Check/install `vcpkg` & use VS CMake/Ninja on Windows; use GitHub Actions CI for Linux, macOS, and Android APK builds; document manual verification steps in `PROGRESS.md`. |
| R2 | **Vulkan driver/MoltenVK/GLES3 divergence across 4 platforms** | Medium | High | Strict RHI abstraction; compile GLSL→SPIR-V→GLES3 via `glslang`+`SPIRV-Cross`; run headless golden-image tests in CI. |
| R3 | **60 FPS mobile budget exceeded by PBR + Shadows + Voxel meshing** | Medium | High | Async job-system meshing for voxels; LODs & instancing; configurable mobile quality tier (half-res shadows, 2 cascades, FXAA). |
| R4 | **C++ Hot-Reload ABI / state corruption** | Medium | Medium | Enforce POD/JSON-serialized state boundary across DLL reload; keep ECS component registry owned by host executable. |
| R5 | **Multiplayer desync / jitter in Game 4** | Medium | Medium | Authoritative server tick, deterministic fixed timestep, snapshot interpolation buffer (100 ms), and single-player bot mode completed first. |
| R6 | **Scope creep across 5 full games** | High | High | Strict Vertical Slice first for every game; lock feature list in `docs/games/<game>.md` before coding; reuse engine systems across games. |
