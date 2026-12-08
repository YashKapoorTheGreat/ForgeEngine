# Changelog

All notable changes and engineering milestones for **Forge Engine** are documented in this file.

## [0.1.0] - 2026-12-08

### Added
- **Engine Foundation (`engine/platform`, `engine/core`, `engine/rhi`, `engine/assets`, `engine/render`)**:
  - SDL3 platform layer (`PlatformContext`, `Window`, `InputState`, `FileSystem`, `DynamicLibrary`, `InstallCrashHandler`) with relative mouse lock, raw unaccelerated mouse deltas, gamepad hot-plug/axes, and multi-touch pointer tracking.
  - Core systems (`Math` with `PerspectiveReversedZ`, `LinearAllocator`, `JobSystem`, `Log` with `spdlog`, `FrameTimer`, `EnTT` `Registry`).
  - Vulkan 1.2 + `VMA` + `volk` RHI backend (`VulkanDevice`) supporting dynamic textures, cubemaps, `Texture2DArray`, automatic mip chains, up to `16x` anisotropic filtering, `magNearest` pixel-art sampling, MSAA targets, SSBOs, and 1-pixel ID readback.
  - Forward+ PBR renderer (`Renderer`) with IBL cubemaps/BRDF LUT, 2048x2048 2x2 shadow atlas (3-cascade CSM + spot shadow, 9-tap PCF), up to 16 point lights, 4x MSAA + alpha-to-coverage foliage, sorted `AlphaBlend` translucency, SSAO, HDR bloom, ACES Filmic tonemapping, edge-directed FXAA + CAS sharpening, atmospheric sky dome (`sky.frag`), and shader-based `DebugViewMode` inspection modes.
  - glTF 2.0 (`cgltf`), PNG/TTF (`stb`), cooked `.fmesh`/`.ftex` serialization, and `SceneSerializer` v2 JSON scene/hierarchy serialization.
- **Physics, Audio, Gameplay, Networking & Scripting**:
  - **Box2D** (v3) `PhysicsWorld2D` (rigid bodies, terrain chains, wheel/weld Suspension joints, raycasts) and **JoltPhysics** `PhysicsWorld3D` (3D rigid bodies, raycasts, `CharacterController3DComponent`).
  - **miniaudio** `AudioEngine` multi-bus mixer (`Master`, `Music`, `SFX`, `UI`), OGG/WAV decoding, 3D spatial attenuation/Doppler, and procedural WAV synthesis/preview.
  - Shared `forge_gameplay` control/camera/simulation suite: `InputMapper` (rebindable KB/mouse/gamepad/triggers), `LookController`, `VirtualTouchController` (multi-touch stick + buffered swipes), `InputBuffer`, `FixedTimestepLoop`, `CharacterMotor`, `FirstPersonCamera`, `ThirdPersonCamera` (wall collision probe, shoulder swap, aim-zoom), `RunnerCamera`, `GameSettings`, `UiToolkit::DrawSettingsMenu`, `ParticleSystem` (100k+ particles @ 60 FPS), `AnimationSystem` (GPU skeletal skinning), `GridPathfinder` (2D A*), `SaveSystem`, and `Localization`.
  - `forge_net` non-blocking UDP host/client (`LanSession`) over Winsock2/POSIX sockets with 20 Hz world snapshots and 100 ms `SnapshotBuffer` interpolation.
  - `forge_scripting` C++ hot-reload DLL host (`HotReloadHost`) and embedded Lua (`LuaScriptEngine` via `sol2`).
- **Standalone Editor (`editor/`)**:
  - Dear ImGui docking shell + ImGuizmo gizmos (`forge_editor`) with Scene Hierarchy, Inspector, Asset Browser, Console, Audio Mixer, Tilemap Editor, Frame Profiler, Undo/Redo stack, Prefab serialization, Play-In-Editor snapshot restore, and `TargetExporter` project staging.
- **Sample Applications & Standalone Games (`examples/`, `games/`)**:
  - Examples: `forge_hello_triangle`, `forge_pbr_demo`, `forge_sandbox_demo`.
  - Standalone games: *Peak Climber*, *Metro Dash*, *Hollowveil*, *Blockforge* (rebuilt voxel sandbox with greedy meshing, 0..15 BFS lighting + AO, 36-slot Minecraft inventory, `2x2`/`3x3` crafting, world item drops, day/night sky, translucent water), and *Apex Drop*.
- **Testing & Documentation**:
  - 47 CTest cases (`36` Catch2 unit tests + `11` headless Vulkan integration & golden-image verification runs).
  - Architecture Decision Records (`docs/ADR/0001..0005`), visual diagnosis (`docs/VISUAL_DIAGNOSIS.md`), controls spec (`docs/CONTROLS_AND_FEEL.md`), honest audit (`docs/AUDIT.md`), per-game design docs (`docs/games/`), and platform build guides.

### Fixed (Post-Initial-Baseline Remediation)
- **Engine Rendering & Controls (Steps 1–3)**:
  - Fixed Vulkan `VK_FRONT_FACE_COUNTER_CLOCKWISE` + outward CCW winding across procedural geometry and `glTF` showcase assets; eliminated sRGB double-gamma in `SpriteBatch2D` / ImGui swapchain pass; replaced blurry box FXAA with edge-directed FXAA + CAS; added `Texture2DArray` + padded atlas UV helpers to prevent tile bleeding; switched to Reversed-Z `[0..1]`; isolated `DebugViewMode` overlays behind explicit debug capability flags.
  - Added raw unaccelerated relative mouse lock (`SetRelativeMouseMode`), response curves/dead zones, virtual multi-touch controls, and shared `CharacterMotor` + `GameCameras`.
- ***Blockforge* (Step 4)**:
  - Rebuilt with `3x3` neighbor-aware greedy meshing, cross-chunk seam rebuilds, `0..15` sunlight + torch/campfire/glowstone BFS lighting, corner AO + quad flip, surface-safe spawn across 100 random seeds, reversed mouse motion & `-Z` mob forward orientation fixes, physical 3D world item drops + `Q` eject + magnet pickup, and full 36-slot (`3x9` + `1x9`) Minecraft inventory with `2x2` pocket and `3x3` workbench crafting.
- **Documentation Sync**:
  - Updated `THIRD_PARTY.md` and `docs/ARCHITECTURE.md` to separate active `vcpkg.json` packages from unlinked/planned external libraries (`glad`/GLES3, `Recast/Detour`, `ENet`), added root `README.md`, `LICENSE`, `CONTRIBUTING.md`, `docs/EDITOR_GUIDE.md`, `docs/ENGINE_API.md`, and platform `docs/BUILD_*.md` guides.
