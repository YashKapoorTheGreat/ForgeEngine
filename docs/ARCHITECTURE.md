# Forge Engine — Architecture & Repository Layout

## 1. Overview

**Forge** is a cross-platform C++20 game engine and standalone editor designed to build 2D and 3D games targeting **Windows**, **Linux**, **macOS**, and **Android**.

### Core Design Principles
- **Strict Modularity**: The runtime engine is composed of layered static libraries (`forge_platform` -> `forge_core` -> `forge_rhi` -> `forge_assets` -> `forge_render` / `forge_physics` / `forge_audio` / `forge_net` / `forge_gameplay` / `forge_scripting`). The standalone **Editor** (`forge_editor`) links the engine libraries as an isolated executable; standalone game binaries **never** link ImGui or editor code.
- **RAII & Ownership**: Zero raw owning `new`/`delete` in engine or game code. Ownership is expressed via `std::unique_ptr`, `std::shared_ptr` (for cached assets), and value/span types.
- **Data-Oriented ECS & Hot Loops**: Game objects are stored in `forge::ecs::Registry` (wrapping `EnTT`), while particle updates, fixed-step character motors, and chunk greedy meshing operate directly on contiguous vectors and arrays.
- **Platform Isolation**: OS windowing, raw mouse/gamepad/touch input, VFS path resolution, shared library loading, and crash handlers live behind `forge_platform` (backed by SDL3 + platform APIs).

---

## 2. Verified Repository Layout

```text
ForgeEngine/
├── .github/
│   └── workflows/
│       ├── ci-desktop.yml          # Windows MSVC, Linux GCC/Clang+ASan, macOS workflows
│       └── ci-android.yml          # Android NDK arm64 CMake + APK verification
├── android/                        # Gradle wrappers & native Android app modules
│   ├── shared_sdl_java/            # SDL3 Java/GameActivity Android glue sources
│   ├── peak_climber/               # Peak Climber Android project & assets
│   ├── metro_dash/                 # Metro Dash Android project & assets
│   ├── hollowveil/                 # Hollowveil Android project & assets
│   ├── blockforge/                 # Blockforge Android project & assets
│   └── apex_drop/                  # Apex Drop Android project & assets
├── assets/
│   └── fonts/                      # Shared runtime TTF fonts (Roboto-Medium.ttf)
├── cmake/
│   ├── CompilerWarnings.cmake      # /W4 /WX (MSVC) and -Wall -Wextra -Wpedantic -Werror
│   └── Sanitizers.cmake            # ASan, UBSan, TSan target options
├── docs/
│   ├── ADR/                        # Architecture Decision Records (0001–0005)
│   ├── evidence/                   # Screenshots, GIFs, CSV/MD profiles, visual diagnosis captures
│   ├── games/                      # Per-game design docs (01_peak_climber.md .. 05_apex_drop.md)
│   ├── ARCHITECTURE.md             # This document
│   ├── AUDIT.md                    # Honest REAL / PARTIAL / MISSING capability audit
│   ├── BUILD_WINDOWS.md            # Windows MSVC/Clang build & troubleshooting guide
│   ├── BUILD_LINUX.md              # Linux GCC/Clang/Sanitizer build & troubleshooting guide
│   ├── BUILD_MACOS.md              # macOS MoltenVK build & troubleshooting guide
│   ├── BUILD_ANDROID.md            # Android NDK + Gradle APK build & troubleshooting guide
│   ├── CONTRIBUTING.md             # Contributor workflow summary
│   ├── CONTROLS_AND_FEEL.md        # Shared input, camera & character feel specification
│   ├── EDITOR_GUIDE.md             # Detailed manual for forge_editor
│   ├── ENGINE_API.md               # Public API reference derived from engine/*/include/
│   ├── PLAN.md                     # Phased engineering plan and exit gates
│   ├── PROGRESS.md                 # Living build & milestone tracker
│   └── VISUAL_DIAGNOSIS.md         # Debug view modes, root causes, and rendering fixes
├── editor/
│   ├── assets/                     # Editor layout, Roboto/Cousine fonts, showcase glTF/audio
│   └── src/                        # Dear ImGui docking shell, gizmos, PIE, undo/redo, exporter
├── engine/
│   ├── platform/                   # SDL3 window, relative mouse/touch/gamepad input, FS, DLLs, crash handler
│   ├── core/                       # GLM math (+Reversed-Z), linear allocator, EnTT ECS, JobSystem, spdlog, profiler
│   ├── rhi/                        # IGpuDevice/ICommandList RHI + Vulkan 1.2 + VMA backend
│   ├── assets/                     # MeshData/TextureData/Material, cgltf glTF 2.0, stb PNG/TTF, SceneSerializer
│   ├── render/                     # Forward+ PBR, IBL, 3-cascade CSM, SSAO, Bloom, MSAA/FXAA, Sky, DebugView, 2D batch
│   ├── physics/                    # Box2D v3 (2D rigid bodies/joints/chains) + JoltPhysics (3D bodies/char ctrl)
│   ├── audio/                      # miniaudio multi-bus mixer, streaming music, 3D spatial audio, synth/WAV helpers
│   ├── gameplay/                   # CharacterMotor, InputMapper, LookController, VirtualTouch, Cameras, Particles, Skinning, A*, Save, UI
│   ├── net/                        # Non-blocking Winsock2/POSIX UDP host/client + 100 ms SnapshotBuffer
│   └── scripting/                  # C++ hot-reload DLL host + Lua/sol2 engine
├── examples/
│   ├── hello_triangle/             # Minimal direct Vulkan+SDL3 spinning triangle sample
│   ├── pbr_demo/                   # 5x5 Metallic/Roughness sphere grid + IBL + CSM demo
│   └── sandbox_demo/               # Jolt crates, skinned character, 3D audio, particles, Lua sample
├── games/
│   ├── peak_climber/               # 2D Box2D physics hill-climb vehicle racer
│   ├── metro_dash/                 # 3D 3-lane endless runner with skinned characters
│   ├── hollowveil/                 # 2.5D Metroidvania action platformer + boss fight
│   ├── blockforge/                 # 3D greedy-meshed voxel sandbox (rebuilt core)
│   └── apex_drop/                  # 3D island battle royale + 15 AI bots + LAN UDP
├── scripts/
│   └── compile_shaders.py          # Compiles engine/render/shaders/*.vert|frag via glslc to CompiledShaders.hpp
├── tests/
│   ├── unit/                       # Catch2 unit tests (core, ECS, input, gameplay, editor, audio, physics, serialization)
│   └── integration/                # Headless Vulkan PBR, particle, skinning & editor picking golden tests
├── .clang-format                   # LLVM-based C++20 formatting rules
├── .clang-tidy                     # Static analysis checks
├── CHANGELOG.md                    # Release and milestone history
├── CMakeLists.txt                  # Root CMake 3.25+ build configuration
├── CMakePresets.json               # Presets: windows-msvc, windows-clang, linux-gcc, linux-clang-asan, macos, android-arm64
├── CONTRIBUTING.md                 # Development setup, coding standards, PR & testing guide
├── Doxyfile                        # Doxygen configuration for engine/ public headers
├── LICENSE                         # MIT License
├── README.md                       # Root overview, quick start, feature matrix, controls, benchmarks
├── THIRD_PARTY.md                  # Dependency license table and asset provenance
└── vcpkg.json                      # Deterministic vcpkg manifest
```

---

## 3. Subsystem Architecture

### 3.1 Build System & Tooling
- **Standard**: C++20 (`CMAKE_CXX_STANDARD 20`, extensions OFF).
- **Build**: CMake 3.25+ with `CMakePresets.json` covering `windows-msvc`, `windows-clang`, `linux-gcc`, `linux-clang-asan`, `macos`, and `android-arm64`.
- **Dependencies**: `vcpkg` in manifest mode (`vcpkg.json`) with optional features (`editor`, `scripting`, `physics3d`, `tests` disabled on Android toolchain builds where only core runtime + 2D physics are compiled).
- **Warnings & Sanitizers**: `/W4 /WX` (MSVC) and `-Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion` (GCC/Clang), plus optional `FORGE_ENABLE_ASAN`, `FORGE_ENABLE_UBSAN`, and `FORGE_ENABLE_TSAN`.

### 3.2 Platform Layer (`forge_platform`)
- **Window & Input**: Backed by **SDL3** (`forge::platform::PlatformContext`, `Window`, `InputState`) providing resizable high-DPI Vulkan windows, raw unaccelerated mouse motion (`SetRelativeMouseMode`), SDL gamepad hot-plug/buttons/axes, and multi-touch pointer history (`TouchPoint`).
- **Filesystem & Native Interop**: `FileSystem` path and file helpers, `DynamicLibrary` (`LoadLibraryW` / `dlopen`) for C++ hot-reload, and `InstallCrashHandler` (`SetUnhandledExceptionFilter` / POSIX signal handler).

### 3.3 Core Systems (`forge_core`)
- **Math**: `glm` (`GLM_FORCE_DEPTH_ZERO_ONE`, right-handed Y-up) plus `PerspectiveReversedZ`, `AABB`, `Ray`, and `Transform`.
- **Memory & Concurrency**: `LinearAllocator` scratch arena and multi-threaded work-stealing `JobSystem` (`ParallelFor`, future-returning `Submit`).
- **ECS, Logging & Profiling**: `forge::ecs::Registry` wrapping `EnTT`, `spdlog` console/file/buffered UI sinks (`Log`), and lightweight frame timing (`FrameTimer`, scoped timers).

### 3.4 RHI & Renderer (`forge_rhi`, `forge_render`)
- **RHI Abstraction (`forge_rhi`)**: Abstract interfaces (`IGpuDevice`, `ISwapchain`, `ICommandList`, `IBuffer`, `ITexture`, `IPipeline`) implemented by **`VulkanDevice`** (`Vulkan 1.2` + `VMA` + `volk`), supporting MSAA resolve targets, cubemaps, `Texture2DArray`, mip generation, up to `16x` anisotropic filtering, `magNearest` pixel-art sampling, SSBOs, push constants, and 1-pixel entity ID readback. *(Note: `BackendType::OpenGLES3` exists only as an enum placeholder; all rendering currently runs through Vulkan.)*
- **3D/2D Renderer (`forge_render`)**:
  - **3D PBR**: Metallic/roughness Cook-Torrance BRDF (GGX/Smith/Fresnel), IBL environment/irradiance/prefilter cubemaps + BRDF LUT, 2048x2048 2x2 shadow atlas (3-cascade CSM + spot shadow, 9-tap PCF), up to 16 Forward+ point lights, procedural atmospheric sky (`sky.frag`) with sun/moon/stars/clouds, Reversed-Z `[0..1]`, and GPU skeletal skinning SSBO.
  - **Passes & Post-Processing**: 4x MSAA + alpha-to-coverage foliage pass (`pbr_cutout`), back-to-front sorted translucent pass (`AlphaBlend`), SSAO, HDR bloom, ACES Filmic tonemapping, edge-directed FXAA + CAS sharpening, configurable gamma/brightness, and `DebugViewMode` inspection modes (gated off unless explicitly enabled by editor/debug tools).
  - **2D UI & Sprites**: Batched `SpriteBatch2D` with `DrawQuad`, `DrawQuadRotated`, `DrawCircle`, `DrawRing`, `DrawLine`, `DrawRectOutline`, TTF bitmap text rendering (`DrawText`), and `BGRA8_SRGB` UI color normalization.

### 3.5 Asset Pipeline (`forge_assets`)
- **Importers & Formats**: `cgltf` (glTF 2.0 meshes/materials/skeletons/clips), `stb_image` / `stb_image_write` (PNG load/save), `stb_truetype` (TTF rasterization), cooked `.fmesh` / `.ftex`, procedural PBR presets and tile generators (`GeneratePaddedTileUv`), and `SceneSerializer` v2 JSON scenes with parent/child hierarchy.

### 3.6 Physics (`forge_physics`)
- **2D Physics**: **Box2D** (v3) `PhysicsWorld2D` (`CreateTerrainChain`, `CreateWheelJoint`, `CreateWeldJoint`, rigid bodies, sensors, 2D raycasts).
- **3D Physics**: **JoltPhysics** `PhysicsWorld3D` (3D rigid bodies, box/sphere colliders, raycasts, and `CharacterController3DComponent`).

### 3.7 Audio (`forge_audio`)
- **miniaudio**: `AudioEngine` multi-bus mixer (`Master`, `Music`, `SFX`, `UI`), OGG/WAV decoding, looping background music, 3D spatialized sound attenuation + Doppler, offline PCM readback for tests, procedural WAV generation/saving, and waveform preview extraction.

### 3.8 Gameplay Systems (`forge_gameplay`)
- **Shared Controls, Cameras & Motor**: `InputMapper`, `LookController`, `VirtualTouchController`, `InputBuffer`, `FixedTimestepLoop`, `CharacterMotor` (acceleration, air control, coyote time, jump buffer, step-up, slope slide), `FirstPersonCamera`, `ThirdPersonCamera` (wall collision probe + shoulder swap + aim-zoom), `RunnerCamera`, `GameSettings`, and `UiToolkit::DrawSettingsMenu`.
- **Simulation & UI**: GPU `AnimationSystem`, `ParticleSystem` (100k+ particles @ 60 FPS with 6 presets, trails, sub-emitters, ground collision), 2D A* `GridPathfinder` (3D Recast/Detour navmesh not yet integrated), `SaveSystem` JSON slots, and `Localization` string tables.

### 3.9 Scripting (`forge_scripting`) & Networking (`forge_net`)
- **Scripting**: `HotReloadHost` (`IGameModule` DLL/SO reload via file timestamp watcher) and `LuaScriptEngine` (`Lua` + `sol2`).
- **Networking**: `forge::net::LanSession` implemented directly over cross-platform non-blocking UDP sockets (`Winsock2` on Windows, `POSIX` sockets on Linux/macOS/Android) using binary `NetWorldPacket` / `ClientInputPacket` messages and a `100 ms` `SnapshotBuffer` interpolation queue (`ENet` from `ADR-0005` is not linked).

### 3.10 Standalone Editor (`forge_editor`)
- Standalone executable (`forge_editor`) using **Dear ImGui** (docking) + **ImGuizmo** rendered via `ImGuiRhiRenderer`.
- Provides Scene Hierarchy (create, duplicate, rename, drag-drop reparenting, delete), Component Inspector (transform, PBR materials, lights, cameras, particle presets, audio preview, skinned animator toggle, Save As Prefab), 3D Viewport (camera fly/orbit/pan/focus, GPU ID picking, orange outline, translate/rotate/scale gizmos), Play-In-Editor (Play/Pause/Stop with full state snapshot restore), Asset Browser (drag-drop instantiation), Console (`spdlog` ring buffer), Audio Mixer, Tilemap Editor, Frame Profiler, Undo/Redo (`UndoStack`), and Target Exporter (staging scene JSON + platform build scripts/manifest).
