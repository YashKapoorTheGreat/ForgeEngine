# Forge Engine — Architecture & Repository Layout

## 1. Overview

**Forge** is a cross-platform C++20 game engine and standalone editor designed to ship 2D and 3D games across **Windows**, **Linux**, **macOS**, and **Android**.

### Core Design Principles
- **Strict Modularity**: The runtime engine is composed of layered static/shared libraries (`forge_platform` → `forge_core` → `forge_rhi` → `forge_render` → `forge_physics` / `forge_audio` / `forge_net` → `forge_engine`). The standalone **Editor** (`forge_editor`) links `forge_engine` as a consumer; runtime targets **never** depend on editor code.
- **RAII & Ownership**: Zero raw owning pointers (`new`/`delete` forbidden in engine/game code). Ownership is expressed via `std::unique_ptr`, `std::shared_ptr` (sparingly, for shared async assets), value types, and arena/pool handles (`Handle<T>` with generation counters).
- **Data-Oriented Design**: ECS components are stored in contiguous archetype/sparse-set arrays. Hot loops (rendering, physics sync, particles, voxel meshing) operate on flat arrays.
- **Cross-Platform First**: Every platform-specific API (Win32, X11/Wayland, Cocoa, Android NDK) is isolated behind `forge_platform`.

---

## 2. Repository Layout

```text
GameEngine/
├── .github/
│   └── workflows/
│       ├── ci-desktop.yml          # Windows (MSVC/Clang), Linux (GCC/Clang + ASan/UBSan/TSan), macOS
│       └── ci-android.yml          # Android NDK APK build + lint
├── cmake/
│   ├── CompilerWarnings.cmake      # -Wall -Wextra -Werror / /W4 /WX
│   ├── Sanitizers.cmake            # ASan, UBSan, TSan options
│   └── PlatformConfig.cmake        # Platform detection & target properties
├── docs/
│   ├── ADR/                        # Architecture Decision Records
│   │   ├── 0001-platform-layer-sdl3.md
│   │   ├── 0002-package-manager-vcpkg.md
│   │   ├── 0003-ecs-entt.md
│   │   ├── 0004-shader-pipeline-glsl-spirv.md
│   │   └── 0005-networking-enet.md
│   ├── games/                      # Per-game design docs (created before each game starts)
│   │   ├── 01-hill-climb.md
│   │   ├── 02-subway-surfers.md
│   │   ├── 03-hollow-knight.md
│   │   ├── 04-minecraft-voxel.md
│   │   └── 05-free-fire-br.md
│   ├── ARCHITECTURE.md             # This document
│   ├── CONTRIBUTING.md             # Build instructions, coding standards, PR checklist
│   ├── PLAN.md                     # Milestone plan, exit criteria, performance budgets, risk register
│   └── PROGRESS.md                 # Living status tracker (done / in progress / blocked / decisions)
├── engine/
│   ├── platform/                   # Window, input, FS, threads, dynamic libs, crash handler
│   ├── core/                       # Math, logging, allocators, job system, ECS wrapper, serialization, events
│   ├── rhi/                        # Render Hardware Interface (Vulkan, MoltenVK, GLES3)
│   ├── render/                     # Forward+ PBR, shadows, skinning, 2D batcher, tilemap, UI, debug draw
│   ├── assets/                     # Asset pipeline, async resource manager, glTF/PNG/OGG/WAV/TTF importers
│   ├── physics/                    # Jolt (3D) and Box2D (2D) integration & ECS components
│   ├── audio/                      # miniaudio 2D/3D spatial mixer & streaming
│   ├── gameplay/                   # Animation, particles, navmesh/A*, input mapping, UI toolkit, save, l10n
│   ├── scripting/                  # C++ hot-reload module loader + optional Lua bindings
│   ├── net/                        # Client/server UDP replication, reliable channels, snapshot interpolation
│   └── runtime/                    # Engine loop, GameApplication entry point, scene/prefab runtime
├── editor/
│   ├── src/                        # ImGui docking shell, panels, gizmos, PIE, undo/redo, exporter
│   └── assets/                     # Editor icons, fonts, layouts
├── games/
│   ├── 01_hill_climb/              # Game 5 in prompt (built 1st in Phase 5)
│   ├── 02_subway_surfers/          # Game 3 in prompt (built 2nd)
│   ├── 03_hollow_knight/           # Game 1 in prompt (built 3rd)
│   ├── 04_voxel_sandbox/           # Game 2 in prompt (built 4th)
│   └── 05_battle_royale/           # Game 4 in prompt (built 5th)
├── tests/
│   ├── unit/                       # Catch2 unit tests (core, math, ECS, serialization, assets, net)
│   └── integration/                # Headless RHI/renderer golden-image comparison tests
├── tools/
│   └── shader_compiler/            # Offline SPIR-V + GLSL ES / MSL cross-compilation helper
├── CMakeLists.txt
├── CMakePresets.json               # Presets: windows-msvc, windows-clang, linux-gcc, linux-clang, macos, android-arm64
├── vcpkg.json                      # vcpkg manifest for all third-party dependencies
├── .clang-format
├── .clang-tidy
├── Doxyfile
└── THIRD_PARTY.md                  # Full dependency & license audit
```

---

## 3. Subsystem Architecture

### 3.1 Build System & Tooling
- **Standard**: C++20 (`CMAKE_CXX_STANDARD 20`, extensions OFF).
- **Build**: CMake 3.25+ with `CMakePresets.json` covering Windows (`cl` and `clang-cl`), Linux (`gcc`, `clang`), macOS (`AppleClang`), and Android (`NDK` toolchain, `arm64-v8a`).
- **Dependencies**: `vcpkg` in manifest mode (`vcpkg.json`) for deterministic versions across all desktop/mobile targets.
- **Static Analysis & Warnings**: `-Wall -Wextra -Wpedantic -Werror` (GCC/Clang) and `/W4 /WX` (MSVC). `.clang-format` (LLVM-based) and `.clang-tidy` enforced in CI.
- **Sanitizers**: AddressSanitizer (ASan), UndefinedBehaviorSanitizer (UBSan), and ThreadSanitizer (TSan) presets for Linux/macOS CI.

### 3.2 Platform Abstraction Layer (`forge_platform`)
- **Window & Input**: Backed by **SDL3** across Win32, X11+Wayland, Cocoa, and Android (`GameActivity` / `NativeActivity`), wrapped in `forge::platform::Window` and `forge::platform::InputState` (keyboard, mouse, gamepad, multi-touch).
- **Filesystem**: Virtual file system (`forge::platform::VFS`) mounting read-only APK/bundle assets (`SDL_IOFromFile` / `AAssetManager`) and writable user save directories (`SDL_GetPrefPath`).
- **Threading & Dynamic Loading**: `std::thread`/`std::jthread` wrappers with thread naming, affinity hints, and `SharedLibrary` (`LoadLibraryW` / `dlopen`) for C++ hot-reload.
- **Crash Handling**: Unhandled exception / signal handler (`SetUnhandledExceptionFilter` on Windows, `sigaction` on POSIX) flushing logs and writing minidump/backtrace to disk.

### 3.3 Core Systems (`forge_core`)
- **Math**: `glm` (headers only) wrapped with Forge conventions (right-handed Y-up, meters, radians, explicit `Vec2`/`Vec3`/`Vec4`/`Mat4`/`Quat`/`AABB`/`Frustum`).
- **Memory Allocators**:
  - `LinearAllocator` / `FrameAllocator` (per-frame scratch, reset each tick).
  - `PoolAllocator` (fixed-size blocks for components/particles).
  - Global tracking allocator in debug/profile builds to detect leaks and enforce budgets.
- **Job System**: Lock-free/work-stealing thread pool (`N - 1` worker threads) supporting task dependencies (`JobHandle`) and parallel-for (`ParallelFor(count, batchSize, fn)`).
- **ECS**: `EnTT` wrapped behind `forge::ecs::Registry` with typed component registration, reflection metadata for serialization/editor inspection, and system scheduling phases (`PreUpdate`, `FixedUpdate`, `Update`, `PostUpdate`, `Render`).
- **Logging & Profiling**: `spdlog` with rotating file sink + console sink + in-editor log buffer. Lightweight scoped profiler (`FORGE_PROFILE_SCOPE`) emitting Chrome Trace JSON and frame-time ring buffers for the editor profiler panel.
- **Serialization**: Versioned binary & JSON (`nlohmann::json`) archives for scenes, prefabs, and save files, with schema migration hooks.

### 3.4 RHI & Renderer (`forge_rhi`, `forge_render`)
- **RHI Abstraction (`forge_rhi`)**:
  - Core objects: `IGpuDevice`, `ISwapchain`, `ICommandList`, `IBuffer`, `ITexture`, `ISampler`, `IPipeline`, `IRenderPass`, `IFence`.
  - **Vulkan 1.3 Backend** (primary): Windows, Linux, Android (API 26+), and macOS (via **MoltenVK**). Uses dynamic rendering (`VK_KHR_dynamic_rendering`) and `VMA` (Vulkan Memory Allocator).
  - **OpenGL ES 3.0+ Backend** (fallback): Android devices without Vulkan 1.1+ support, and headless/software-rasterized CI testing (Mesa/ANGLE/SwiftShader).
  - **Future Native Metal Backend**: Planned post-MoltenVK if macOS performance/features require direct `MTLDevice` access; RHI interfaces do not leak Vulkan types.
- **Renderer (`forge_render`)**:
  - **3D Pipeline**: Forward+ (clustered/tiled light culling for directional + point + spot lights), PBR metallic-roughness BRDF, Cascaded Shadow Maps (CSM), GPU skeletal skinning, hardware instancing.
  - **Post-Processing**: HDR bloom, ACES Filmic tone mapping, FXAA, gamma correction.
  - **2D Pipeline**: Dynamic sprite batcher (sorted by texture/layer/blend), tilemap chunk renderer, SDF/bitmap text renderer, 9-slice UI renderer.
  - **Debug Draw**: Line/box/sphere/frustum/navmesh wireframe overlay.

### 3.5 Asset Pipeline (`forge_assets`)
- **Importers**: `cgltf` (glTF 2.0 meshes, materials, skeletons, animations), `stb_image` (PNG/JPG/TGA), `miniaudio` decoders (WAV/OGG/MP3/FLAC), `stb_truetype` (TTF font atlases).
- **Async Resource Manager**: Generation-counted `AssetHandle<T>`, background loading on `forge_core` job system, fallback placeholder assets while streaming, hot-reload file watcher in dev builds.
- **Cooked Assets**: `.fmesh`, `.ftex`, `.fanim`, `.fscene` versioned binary formats for fast mobile loading.

### 3.6 Physics (`forge_physics`)
- **3D Physics**: **JoltPhysics** (bodies, colliders, character virtual controller, raycasts/shapecasts, triggers).
- **2D Physics**: **Box2D** (v3) (rigid bodies, box/circle/capsule/chain shapes, wheel/revolute joints for Hill Climb, sensors).
- **ECS Sync**: Fixed-timestep accumulator (`FixedUpdate` at 60 Hz) synchronizing `Transform` ↔ physics bodies.

### 3.7 Audio (`forge_audio`)
- **miniaudio**: Multi-bus mixer (`Master`, `Music`, `SFX`, `UI`), 2D/3D spatialization (listener attached to camera/player, distance attenuation, Doppler), OGG/WAV streaming.

### 3.8 Gameplay Systems (`forge_gameplay`)
- **Animation**: 3D skeletal clip blending & state machine; 2D sprite sheet frame/state animator.
- **Particles**: Pooled CPU-simulated / instanced-rendered 2D & 3D particle emitters.
- **Pathfinding**: Grid A* (2D) and **Recast/Detour** navmesh (3D bots for Game 4).
- **UI Toolkit**: Anchor/layout-based UI canvas for menus, HUDs, virtual touch joysticks/buttons, sliders, and localization string keys.
- **Input Mapping**: Action/Axis map supporting keyboard, mouse, gamepad, and touch gestures (tap, swipe, virtual stick).
- **Save & Localization**: Versioned JSON/binary save slots; UTF-8 CSV/JSON string tables with runtime language switching.

### 3.9 Scripting (`forge_scripting`)
- **C++ Hot-Reload**: Game projects compile to a shared library (`game_module.dll` / `.so` / `.dylib`). Editor/runtime watches file timestamp, serializes scene state, unloads old DLL, loads new DLL, and restores state.
- **Lua (Optional)**: `Lua 5.4` + `sol2` bindings for rapid gameplay prototyping/config scripting.

### 3.10 Networking (`forge_net`)
- **Transport**: **ENet** (UDP with reliable sequenced, reliable unsequenced, and unreliable channels).
- **Replication**: Authoritative server tick (20–30 Hz), client input commands, entity snapshot delta-compression, snapshot interpolation buffer, and client-side prediction/reconciliation for player movement (used in Game 4).

### 3.11 Editor (`forge_editor`)
- Standalone executable (`forge-editor`) using **Dear ImGui** (docking branch) + **ImGuizmo** rendered via `forge_rhi`.
- **Panels**: Scene Hierarchy, Component Inspector, Asset Browser, 2D/3D Viewport (with translate/rotate/scale gizmos), Play-In-Editor (PIE), Undo/Redo command history, Prefab Editor, Tilemap Editor, Frame Profiler, and One-Click Target Exporter (Windows/Linux/macOS/Android APK).
