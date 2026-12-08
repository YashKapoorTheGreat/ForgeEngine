# Forge Engine

**Forge** is an original C++20 cross-platform game engine, standalone Dear ImGui scene editor (`forge_editor`), and five playable standalone games (*Peak Climber*, *Metro Dash*, *Hollowveil*, *Blockforge*, and *Apex Drop*) powered by Vulkan 1.2 PBR rendering, JoltPhysics (3D), Box2D v3 (2D), `miniaudio`, EnTT, and SDL3 across Windows, Linux, macOS, and Android.

[![CI Desktop](https://github.com/YashKapoorTheGreat/ForgeEngine/actions/workflows/ci-desktop.yml/badge.svg)](.github/workflows/ci-desktop.yml)
[![CI Android](https://github.com/YashKapoorTheGreat/ForgeEngine/actions/workflows/ci-android.yml/badge.svg)](.github/workflows/ci-android.yml)
![Windows Build](https://img.shields.io/badge/Windows_MSVC-47%2F47_CTest_Pass-brightgreen)
![Android Build](https://img.shields.io/badge/Android_arm64-APKs_Built_(Device_Unverified)-yellow)
![Linux & macOS](https://img.shields.io/badge/Linux_%26_macOS-CI_Configured_(Unverified_Locally)-lightgrey)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

> **Status & Honesty Note**: Core engine subsystems (`forge_core`, `forge_rhi` Vulkan, `forge_render`, `forge_assets`, `forge_audio`, `forge_physics`, `forge_gameplay`, `forge_net`, `forge_scripting`) and `forge_editor` pass **47/47 automated CTest suites** on Windows MSVC. Standalone games and non-Windows platforms remain marked **PARTIAL** per [docs/AUDIT.md](docs/AUDIT.md): *Blockforge* completed its engine-level Step 1–4 rebuild (with listed gaps), *Peak Climber*, *Metro Dash*, *Hollowveil*, and *Apex Drop* compile and render playable Phase 5 baselines queued for per-game control/visual upgrades, `OpenGLES3` and 3D `Recast/Detour` remain **MISSING**, and Linux/macOS/on-device Android runtime execution are **UNVERIFIED** in this environment.

---

## Table of Contents

1. [Overview & Status](#forge-engine)
2. [Screenshots & Gameplay GIFs](#2-screenshots--gameplay-gifs)
3. [What Is in This Repository](#3-what-is-in-this-repository)
4. [Feature Status Matrix (`REAL` / `PARTIAL` / `STUB` / `MISSING`)](#4-feature-status-matrix)
5. [Architecture Overview & Repository Tree](#5-architecture-overview--repository-tree)
6. [Requirements](#6-requirements)
7. [Build Instructions](#7-build-instructions)
8. [Quick Start (`forge_editor`)](#8-quick-start)
9. [Controls Reference](#9-controls-reference)
10. [How to Create a New Game with Forge](#10-how-to-create-a-new-game-with-forge)
11. [Editor Guide](#11-editor-guide)
12. [The Five Games](#12-the-five-games)
13. [Testing, Sanitizers & Profiling](#13-testing-sanitizers--profiling)
14. [Performance Benchmarks](#14-performance-benchmarks)
15. [Known Issues & Limitations](#15-known-issues--limitations)
16. [Roadmap](#16-roadmap)
17. [Third-Party Libraries & Asset Credits](#17-third-party-libraries--asset-credits)
18. [Disclaimer](#18-disclaimer)
19. [Contributing, Code Style & License](#19-contributing-code-style--license)

---

## 2. Screenshots & Gameplay GIFs

All captures below are real screenshots and frame sequences rendered directly by current engine, editor, and game binaries under `docs/evidence/` (never mockups).

### Standalone Editor (`forge_editor`)

![Forge Editor Full Workbench](docs/evidence/editor/editor_full.png)

### The Five Standalone Games

| *Peak Climber* (2D Physics Racer) | *Metro Dash* (3D 3-Lane Runner) | *Hollowveil* (2.5D Metroidvania) |
|---|---|---|
| ![Peak Climber](docs/evidence/games/peak_climber/gameplay_hills.png) | ![Metro Dash](docs/evidence/games/metro_dash/gameplay_run.png) | ![Hollowveil](docs/evidence/games/hollowveil/gameplay.png) |
| ![Peak Climber GIF](docs/evidence/games/peak_climber/driving_hills.gif) | ![Metro Dash GIF](docs/evidence/games/metro_dash/running.gif) | ![Hollowveil GIF](docs/evidence/games/hollowveil/gameplay.gif) |

| *Blockforge* (Rebuilt 3D Voxel Sandbox) | *Apex Drop* (3D Island Battle Royale) |
|---|---|
| ![Blockforge Gameplay](docs/evidence/games/blockforge/gameplay.png) | ![Apex Drop Gameplay](docs/evidence/games/apex_drop/gameplay.png) |
| ![Blockforge GIF](docs/evidence/games/blockforge/gameplay.gif) | ![Apex Drop GIF](docs/evidence/games/apex_drop/gameplay.gif) |

---

## 3. What Is in This Repository

| Component | Path | Target Binary | Honest Status | Description |
|---|---|---|---|---|
| **Forge Engine** | `engine/` | 10 static C++20 libraries | **PARTIAL** | Modular engine (`platform`, `core`, `rhi`, `assets`, `render`, `physics`, `audio`, `gameplay`, `net`, `scripting`). Windows/Vulkan passes 47/47 tests; `OpenGLES3` fallback and 3D Recast navmesh are `MISSING`; Linux/macOS runtime unverified locally. |
| **Forge Editor** | `editor/` | `forge_editor` | **REAL** (Windows) | Standalone Dear ImGui docking + ImGuizmo workbench with Viewport picking, PIE snapshot/restore, Prefabs, Tilemap Editor, Audio Mixer, Undo/Redo, Profiler, and Target Exporter. |
| **Game 1: *Peak Climber*** | `games/peak_climber/` | `forge_peak_climber` | **PARTIAL** | Box2D v3 wheel-joint hill-climb vehicle racer with 4 vehicles, 4 stages, upgrades, garage, and 2.5D PBR terrain. Compiles cleanly on Windows/Android; queued for Item 7 art/control remediation. |
| **Game 2: *Metro Dash*** | `games/metro_dash/` | `forge_metro_dash` | **PARTIAL** | 3D 3-lane endless runner with 4 GPU-skinned characters, ramps, trains, power-ups, and shop. Compiles cleanly on Windows/Android; queued for Item 5 visual/control upgrades. |
| **Game 3: *Hollowveil*** | `games/hollowveil/` | `forge_hollowveil` | **PARTIAL** | 2.5D Metroidvania with dash, wall-jump, double-jump, pogo-slash, charms, benches, and Warden boss arena. Compiles cleanly; queued for Item 6 visual/control remediation. |
| **Game 4: *Blockforge*** | `games/blockforge/` | `forge_blockforge` | **PARTIAL** (**REAL** core) | Rebuilt 3D voxel sandbox: `3x3` greedy meshing, `0..15` BFS lighting + AO, `36`-slot Minecraft inventory, `2x2`/`3x3` crafting, world item drops, mobs, day/night sky, translucent water. Remaining gaps listed in Section 12 & Section 15. |
| **Game 5: *Apex Drop*** | `games/apex_drop/` | `forge_apex_drop` | **PARTIAL** | 180x180 m island battle royale with glider drop, 4 weapons, storm wall, 15 `GridPathfinder` bots, and `forge_net` LAN UDP. Compiles cleanly; queued next for Item 4 Recast/control/HUD upgrades. |
| **Engine Samples** | `examples/` | 3 sample executables | **REAL** (Windows) | `forge_hello_triangle` (raw Vulkan), `forge_pbr_demo` (5x5 PBR grid), `forge_sandbox_demo` (Jolt + skinning + audio + particles + Lua). |

---

## 4. Feature Status Matrix

Status tags follow [docs/AUDIT.md](docs/AUDIT.md):
- **REAL**: Implemented end-to-end, backed by failing-sensitive CTest assertions and visual/signal evidence.
- **PARTIAL**: Implemented and working on Windows or unit checks, with cross-platform execution or secondary scope incomplete.
- **STUB**: Minimal interface/placeholder exists without real backend implementation.
- **MISSING**: Not yet implemented.

| System | Feature | Status | Details & Evidence |
|---|---|---|---|
| **Rendering (`forge_rhi`, `forge_render`)** | Vulkan 1.2 + VMA RHI (`VulkanDevice`) | **REAL** | Dynamic textures, mip chains, `Texture2DArray`, cubemaps, up to 16x aniso, `magNearest`, SSBOs, 1px ID readback |
| | OpenGL ES 3.0 Fallback (`BackendType::OpenGLES3`) | **MISSING** | Enum exists (`RhiTypes.hpp`); falls back to Vulkan (`VulkanDevice.cpp`); no GLES3 backend yet |
| | Forward+ PBR + IBL + CSM Shadows | **REAL** | GGX/Smith BRDF, irradiance/prefilter/BRDF LUT, 2048x2048 3-cascade CSM + spot atlas, up to 16 point lights (`#41`, `#47`) |
| | HDR, Bloom, SSAO, MSAA 4x/A2C, FXAA, Reversed-Z | **REAL** | RGBA16F target, Reversed-Z `[0..1]`, 4x MSAA + A2C foliage, depth-aware SSAO blur, ACES Filmic, FXAA fallback (`#44`) |
| | `DebugViewMode` & Release Guard | **REAL** | 9 debug views (`Wireframe`, `ChunkBorders`, `UvVisualization`, `Normals`, `LightValues`, `AoOnly`, `AtlasTileIndex`, `Depth`, `BoundingBoxes`), stripped unless `SetDebugOverlayCapable(true)` |
| | Atmospheric Sky & Translucent Sort | **REAL** | Procedural day/sunset/night `sky.frag` (sun/moon/stars/clouds) + back-to-front sorted `AlphaBlend` water pass |
| | 2D HUD & Bitmap Text (`SpriteBatch2D`) | **REAL** | Rotated quads, rings, lines, circles, `stb_truetype` TTF rasterized text (`Roboto-Medium.ttf`), sRGB UI correction |
| **Physics (`forge_physics`)** | 2D Rigid Bodies & Vehicle Joints (`Box2D` v3) | **REAL** | `PhysicsWorld2D` chains, box/circle colliders, wheel suspension joints, weld joints, raycasts (`#28`, `#29`) |
| | 3D Rigid Bodies & Character Controller (`JoltPhysics`) | **REAL** | `PhysicsWorld3D` dynamic/static boxes/spheres, raycasts, `CharacterController3DComponent` (`#30`) |
| | Shared Engine `CharacterMotor` & `GameCameras` | **REAL** | Accel/decel, air control, coyote time, jump buffer, step-up, slope slide, `FirstPersonCamera`, `ThirdPersonCamera` ray-probe collision (`#7`, `#35`); wired in *Blockforge*, pending migration in other 4 games |
| **Audio (`forge_audio`)** | Multi-Bus Mixer & 3D Spatialization (`miniaudio`) | **REAL** | `Master`/`Music`/`SFX`/`UI` buses, OGG/WAV decode, music streaming, distance attenuation + Doppler, offline test mix (`#4`) |
| **Particles (`forge_gameplay`)** | CPU/Instanced 3D & 2D Particle System | **REAL** | **110,000+ particles < 16.6 ms** on `JobSystem`, 6 presets (`Fire`, `Smoke`, `Sparks`, `Explosion`, `Rain`, `Magic`), trails, sub-emitters, ground collision (`#24`, `#43`) |
| **Animation (`forge_gameplay`)** | GPU Skeletal Skinning & Blit Sprite Anim | **REAL** | `SkinnedAnimatorComponent`, bone matrix SSBO uploaded in `Renderer`, glTF joints/clips (`#33`) |
| **ECS & Core (`forge_core`)** | `EnTT` Registry, Math, JobSystem, Allocator, Log | **REAL** | `Registry`, `PerspectiveReversedZ`, 11-worker `JobSystem` `ParallelFor`, `LinearAllocator`, `spdlog` console ring sink (`#1`, `#9`, `#16`, `#18`, `#19`) |
| **Pathfinding (`forge_gameplay`)** | 2D A* (`GridPathfinder`) | **REAL** | 2D grid obstacle A* verified (`#2`, `#31`) and active in *Apex Drop* |
| | 3D Navmesh (`Recast & Detour`) | **MISSING** | Listed in early design docs (`THIRD_PARTY.md` notes unlinked); not yet added to `vcpkg.json` or C++ (`GridPathfinder` covers ground AI) |
| **Scripting (`forge_scripting`)** | C++ DLL Hot-Reload & Embedded Lua | **REAL** | Timestamp-watched `HotReloadHost` (`hot_reload_sample.dll`) + `LuaScriptEngine` via `sol2` (`#14`); disabled on Android (`FORGE_BUILD_SCRIPTING=OFF`) |
| **Networking (`forge_net`)** | Non-Blocking UDP (`Winsock2` / `POSIX`) | **REAL** | `LanSession` host/client packets + 100 ms `SnapshotBuffer` interpolation (`#17`); supersedes planned `ENet` |
| **Asset Pipeline (`forge_assets`)** | glTF 2.0 (`cgltf`), PNG/TTF (`stb`), `.fmesh`/`.ftex`, Scenes | **REAL** | 5-map PBR glTF loading, `SceneSerializer` v2 hierarchy JSON, `Texture2DArray` & padded atlas tile UV helpers (`#3`, `#8`, `#23`, `#32`, `#47`) |
| **Editor Tools (`forge_editor`)** | ImGui Docking Workbench, Gizmos, PIE, Undo/Redo | **REAL** | Hierarchy, Inspector, Asset Browser drag-drop, GPU ID picking, ImGuizmo, Audio Mixer, Tilemap Editor, Profiler (`#10`, `#19`, `#22`, `#36`) |
| | Cross-Platform `TargetExporter` | **PARTIAL** | Stages `assets/main.fscene.json`, `forge_export.json`, and target build script / `AndroidManifest.xml` (`#34`); does not directly compile native binaries on host without running CMake/Gradle |

---

## 5. Architecture Overview & Repository Tree

Full architecture details live in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and Architecture Decision Records under `docs/ADR/`.

### Module Dependency Layers

```mermaid
flowchart TB
    subgraph Platform["Platform & Foundation"]
        PF["forge::platform (SDL3, Input, VFS, DLL, Crash)"]
        CR["forge::core (Math/Reversed-Z, EnTT ECS, JobSystem, Log)"]
        RH["forge::rhi (Vulkan 1.2 + VMA, Swapchain, ICommandList)"]
    end

    subgraph Middleware["Engine Subsystems"]
        AS["forge::assets (cgltf, stb, SceneSerializer v2)"]
        RD["forge::render (Forward+ PBR, IBL, CSM, SSAO, Bloom, MSAA, SpriteBatch2D)"]
        PH["forge::physics (Box2D v3 2D + JoltPhysics 3D)"]
        AU["forge::audio (miniaudio Mixer + 3D Spatial)"]
        GP["forge::gameplay (CharacterMotor, InputMapper, Cameras, Particles, Skinning, A*, UI)"]
        NT["forge::net (Winsock2/POSIX UDP + SnapshotBuffer)"]
        SC["forge::scripting (HotReloadHost + Lua/sol2)"]
    end

    subgraph Apps["Isolated Consumers (Zero Game<->Editor Coupling)"]
        ED["forge_editor (Dear ImGui + ImGuizmo + PIE + Exporter)"]
        GM["5 Standalone Games + 3 Examples"]
        TS["tests/ (Catch2 Unit + Headless Vulkan Integration)"]
    end

    CR --> PF
    RH --> PF
    RH --> CR
    AS --> CR
    AS --> PF
    RD --> RH
    RD --> AS
    PH --> CR
    AU --> CR
    GP --> RD
    GP --> PH
    GP --> PF
    NT --> CR
    SC --> CR
    SC --> PF

    ED --> RD
    ED --> PH
    ED --> AU
    ED --> GP
    GM --> RD
    GM --> PH
    GM --> AU
    GM --> GP
    GM --> NT
    TS --> RD
    TS --> PH
    TS --> AU
    TS --> GP
    TS --> NT
    TS --> SC
```

### Repository Folder Tree

```text
ForgeEngine/
├── .github/workflows/    # GitHub Actions CI workflows for desktop presets and Android NDK builds
├── android/              # Gradle wrapper (8.12), SDL3 Java bridge, and 5 Android app modules
├── assets/               # Shared runtime TrueType font asset (Roboto-Medium.ttf)
├── cmake/                # Strict compiler warning rules (/W4 /WX, -Wall -Werror) and sanitizer options
├── docs/                 # Architecture, audit, ADRs, game design docs, build guides, API ref & evidence
├── editor/               # Standalone Dear ImGui + ImGuizmo scene editor executable and showcase assets
├── engine/               # Modular C++20 runtime libraries (platform, core, rhi, assets, render, physics, audio, gameplay, net, scripting)
├── examples/             # Three progressive SDK sample apps (hello_triangle, pbr_demo, sandbox_demo)
├── games/                # Five standalone games (peak_climber, metro_dash, hollowveil, blockforge, apex_drop)
├── scripts/              # Offline GLSL-to-SPIR-V shader compilation script using Vulkan SDK glslc
└── tests/                # Catch2 unit tests and headless Vulkan golden-image integration tests
```

---

## 6. Requirements

| Requirement | Version / Specification | Notes |
|---|---|---|
| **C++ Compiler** | C++20 (`MSVC 19.38+` / tested on `MSVC 19.51.36248`, `GCC 13+`, `Clang 17+`, or AppleClang Xcode 15+) | C++20 extensions disabled; strict warnings-as-errors enabled |
| **CMake & Build Tool** | `CMake >= 3.25` + `Ninja` (tested on `CMake 4.3.1-msvc1`, `Ninja 1.13.2`) | Presets configured in [CMakePresets.json](CMakePresets.json) |
| **Package Manager** | `vcpkg` (manifest mode via [vcpkg.json](vcpkg.json)) | Tested baseline `0e54c56a29db185d784a3afeb864b8ca822c1866`; requires `VCPKG_ROOT` set |
| **GPU / Graphics API** | Vulkan `1.2+` hardware/driver | **Windows/Linux**: Vulkan ICD driver. **macOS**: LunarG Vulkan SDK / **MoltenVK**. **Android**: Vulkan API 28+ device *(Note: `OpenGLES3` fallback is currently `MISSING`)* |
| **Android SDK / NDK** | `compileSdk 35`, `minSdk 28`, `targetSdk 35`, **JDK 17+**, `Gradle 8.12`, **NDK r28 (`28.2.13676358`)** locally or `26.3.11579264` (CI) | Requires `ANDROID_NDK_HOME` matching NDK toolchain; ABIs: `arm64-v8a` |
| **Optional Shader & Doc Tools** | LunarG Vulkan SDK (`glslc`) & `Doxygen` | Only needed if editing `engine/render/shaders/*.vert/.frag` (`scripts/compile_shaders.py`) or generating HTML docs (`Doxyfile`) |
| **Disk Space** | **~5–6 GB free** for desktop + Android builds (`build/windows-msvc` measured at `2.30 GB`; `build/android-arm64` at `1.00 GB`; plus vcpkg cache) | Clean checkout without build artifacts is `< 100 MB` (including `docs/evidence/`) |

---

## 7. Build Instructions

Every preset pulls dependencies automatically via `vcpkg` manifest mode during configure. Always run compiled binaries from the **repository root** so relative asset paths (`assets/fonts/`, `editor/assets/`) resolve correctly.

<details>
<summary><strong>Windows (<code>windows-msvc</code> / <code>windows-clang</code>) — VERIFIED</strong> (Click to expand)</summary>

Detailed troubleshooting: [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md).

Run from an **x64 Native Tools Command Prompt for VS 2022/2026** (or PowerShell after sourcing `VsDevCmd.bat -arch=x64` / `vcvars64.bat`) so `cl.exe`, `cmake.exe`, and `ninja.exe` are on `PATH`:

```powershell
# 1. Clone the repository
git clone https://github.com/YashKapoorTheGreat/ForgeEngine.git
cd ForgeEngine

# 2. Point VCPKG_ROOT to your vcpkg checkout (Visual Studio bundled path shown; or your standalone vcpkg clone)
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"

# 3. Configure (fetches & builds manifest dependencies via vcpkg on first run)
cmake --preset windows-msvc

# 4. Build editor, engine libraries, examples, all 5 games, and tests
cmake --build --preset windows-msvc

# 5. Run the full 47-test suite
ctest --preset windows-msvc --output-on-failure

# 6. Run editor or any game from repo root
.\build\windows-msvc\editor\forge_editor.exe
.\build\windows-msvc\games\blockforge\forge_blockforge.exe
.\build\windows-msvc\games\peak_climber\forge_peak_climber.exe
.\build\windows-msvc\games\metro_dash\forge_metro_dash.exe
.\build\windows-msvc\games\hollowveil\forge_hollowveil.exe
.\build\windows-msvc\games\apex_drop\forge_apex_drop.exe
```

</details>

<details>
<summary><strong>Linux (<code>linux-gcc</code> / <code>linux-clang-asan</code>) — UNVERIFIED LOCALLY</strong> (Click to expand)</summary>

> **Verification Notice**: **UNVERIFIED** — developed on a Windows host; steps follow [.github/workflows/ci-desktop.yml](.github/workflows/ci-desktop.yml) and [CMakePresets.json](CMakePresets.json) and have not been locally executed on a Linux machine. See [docs/BUILD_LINUX.md](docs/BUILD_LINUX.md).

```bash
# 1. Install system X11/Wayland/Vulkan dev packages (Ubuntu 24.04)
sudo apt-get update
sudo apt-get install -y \
  build-essential cmake ninja-build pkg-config git curl zip unzip tar \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev \
  libwayland-dev libxkbcommon-dev libgl1-mesa-dev libvulkan-dev

# 2. Clone repository & bootstrap vcpkg (if not already installed)
git clone https://github.com/YashKapoorTheGreat/ForgeEngine.git
cd ForgeEngine
git clone https://github.com/microsoft/vcpkg.git ../vcpkg
../vcpkg/bootstrap-vcpkg.sh
export VCPKG_ROOT="$(realpath ../vcpkg)"

# 3. Configure, build & test (GCC)
cmake --preset linux-gcc
cmake --build --preset linux-gcc
ctest --preset linux-gcc --output-on-failure

# 4. Run editor or games from repo root
./build/linux-gcc/editor/forge_editor
./build/linux-gcc/games/blockforge/forge_blockforge
```

</details>

<details>
<summary><strong>macOS (<code>macos</code> via MoltenVK) — UNVERIFIED LOCALLY</strong> (Click to expand)</summary>

> **Verification Notice**: **UNVERIFIED** — developed on a Windows host; steps follow [.github/workflows/ci-desktop.yml](.github/workflows/ci-desktop.yml) and [CMakePresets.json](CMakePresets.json) and have not been locally executed on macOS. Requires Apple Xcode CLT + LunarG Vulkan SDK (MoltenVK). See [docs/BUILD_MACOS.md](docs/BUILD_MACOS.md).

```bash
# 1. Clone repository & prepare vcpkg + Vulkan SDK (MoltenVK)
git clone https://github.com/YashKapoorTheGreat/ForgeEngine.git
cd ForgeEngine
export VCPKG_ROOT="$HOME/vcpkg"
# source "$HOME/VulkanSDK/<version>/setup-env.sh"

# 2. Configure, build & test
cmake --preset macos
cmake --build --preset macos
ctest --preset macos --output-on-failure

# 3. Run editor or a game from repo root
./build/macos/editor/forge_editor
./build/macos/games/blockforge/forge_blockforge
```

</details>

<details>
<summary><strong>Android (<code>android-arm64</code> + Gradle APKs) — Cross-Compile VERIFIED / On-Device UNVERIFIED</strong> (Click to expand)</summary>

> **Verification Notice**: Native `arm64-v8a` cross-compilation (`lib*.so` + Gradle `assembleDebug` producing all 5 APKs) is **VERIFIED** on Windows. **On-device APK installation and runtime launch are UNVERIFIED** (no physical Android hardware or emulator was attached). See [docs/BUILD_ANDROID.md](docs/BUILD_ANDROID.md).

```powershell
# 1. Set vcpkg and Android NDK paths (PowerShell)
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
$env:ANDROID_NDK_HOME = "$env:LOCALAPPDATA\Android\Sdk\ndk\28.2.13676358"

# 2. Cross-compile core engine libraries and all 5 game shared libraries (.so)
cmake --preset android-arm64
cmake --build --preset android-arm64

# 3. Package signed debug APKs via Gradle 8.12
cd android
.\gradlew.bat :blockforge:assembleDebug :peak_climber:assembleDebug :metro_dash:assembleDebug :hollowveil:assembleDebug :apex_drop:assembleDebug
cd ..

# 4. Install onto a Vulkan-capable Android 9+ (API 28+) device (UNVERIFIED)
adb install -r android\blockforge\build\outputs\apk\debug\blockforge-debug.apk
```

</details>

---

## 8. Quick Start

1. After building `windows-msvc`, launch `forge_editor` from the repository root:
   ```powershell
   .\build\windows-msvc\editor\forge_editor.exe
   ```
2. **Load & Explore the Showcase Scene**:
   - The editor boots directly into its auto-populated Showcase Scene (`ShowcaseScene.hpp`), generating procedural `forge_visor.gltf` (5 PBR PNG texture maps) and WAV cues under `editor/assets/`.
   - **What you see immediately**: `ForgeVisor_glTF` on `HeroPedestal`, a `1x5` PBR roughness/metallic sphere row (`PBR_Sphere_0..4`), a 6-crate Jolt physics pyramid (`Crate_0_0..Crate_2_0`), an animated `AnimatedBot`, a `FireBrazier` emitting 500 particles/s, and an orbiting `AudioBeacon_3D`.
3. **What to Try First**:
   - Hold `RMB` + `WASD` (`E`/`Q` up/down) inside the **Viewport** to fly around; hold `Alt + LMB` to orbit or scroll wheel to zoom.
   - Left-click `ForgeVisor_glTF` in the viewport (GPU ID buffer picking) and drag its Translate gizmo (`W`, toggle Rotate `E` / Scale `R`).
   - Switch to **Inspector** -> select `FireParticles` -> click `Magic` / `Sparks` / `Explosion` particle presets.
   - Click **Play** in the top toolbar to watch the Jolt physics crate pyramid collapse, the `AnimatedBot` walk, and 3D spatial audio play; click **Stop** to restore the exact pre-Play scene snapshot.

---

## 9. Controls Reference

### Rebinding Keys
- **In *Blockforge***: Open **Pause (`Esc`) -> Settings** (`UiToolkit::DrawSettingsMenu`). Click any action row under Keybinds (`MoveForward`, `MoveBack`, `MoveLeft`, `MoveRight`, `Jump`, `Sprint`, `Primary`, `Secondary`, `DropItem`), press the new key, and the binding saves automatically to `blockforge.json` via `GameSettings` + `InputMapper`.
- **Other 4 Games (*Peak Climber*, *Metro Dash*, *Hollowveil*, *Apex Drop*)**: Currently use fixed keyboard/mouse/touch bindings in their respective `MainApp.cpp` and await Item 4–7 migration to shared `InputMapper` / `UiToolkit::DrawSettingsMenu`.

### Control Tables

| Target | Keyboard | Mouse | Gamepad | Touch (Android) |
|---|---|---|---|---|
| **Editor (`forge_editor`)** | `RMB`+`WASD`/`EQ` Fly, `W`/`E`/`R` Gizmos, `X` World/Local, `F` Focus, `Ctrl+D` Duplicate, `Ctrl+Z`/`Ctrl+Y` Undo/Redo, `Space` Sim pulse | `LMB` Pick entity, `RMB`+Move Look, `Alt+LMB` Orbit, `MMB` Pan, Wheel Zoom / Fly Speed | — | — |
| ***Blockforge*** | `WASD` Move, `Space` Jump, `LShift` Sprint, `L`/`R` Mouse Look (`LookController`), `J`/`K` Primary/Secondary, `Q`/`Ctrl+Q` Eject 1/Stack, `1–9` Hotbar, `E`/`C` 2x2 Bag, `F` Fly (`LCtrl`/`C` Descend), `F5` Sky Time, `Esc` Pause/Settings *(Rebindable)* | Raw captured look in Play mode, `LMB` Mine/Attack, `RMB` Place / Open `3x3` Crafting Table, Wheel Hotbar; UI Drag/Drop/`Shift+LMB` Quick-Move | `L-Stick` Move, `R-Stick` Look, `South (A)` Jump, `LB` Sprint, `West (X)` Drop, `RT`/`LT` Primary/Secondary | Left virtual thumbstick + Right look pad (`blockedNormRects`), touch `MINE`/`PLACE`/`JUMP`/`FLY`/`DROP`/`CRAFT`/`PAUSE`, tap Hotbar |
| ***Peak Climber*** | `D`/`Right`/`W` Gas & Nose Up, `A`/`Left`/`S` Brake/Reverse & Nose Down, `R` Restart, `Esc`/`P` Pause *(Fixed)* | Click `GAS` / `BRAKE` HUD pedals & menu UI | *Not wired yet* | Touch hold `BRAKE` (bottom-left) and `GAS` (bottom-right) HUD pedals |
| ***Metro Dash*** | `A`/`Left` & `D`/`Right` Lane switch, `W`/`Up`/`Space` Jump, `S`/`Down` Roll/Fast-Fall, `E`/`B`/`LShift` Hoverboard, `Esc`/`P` Pause *(Fixed)* | `LMB` Drag Swipe (Left/Right/Up/Down, >28px) & HUD buttons | *Not wired yet* | Touch Swipes (`VirtualTouchController` left/right/up/down) + `BOARD ACTIVE` pill |
| ***Hollowveil*** | `A`/`Left` & `D`/`Right` Move, `W`/`Space`/`K`/`Up` Jump, `J` Slash (`W+J` Up, `S+J` Pogo), `LShift`/`L` Dash, `H`/`U` Focus Heal, `E` Bench/Interact, `C` Charms, `Esc`/`P` Pause *(Fixed)* | `LMB` Slash (below HUD top bar) & UI buttons | *Not wired yet* | Touch pad `LEFT`/`RIGHT` + `JUMP`/`SLASH`/`DASH`/`HEAL` buttons + contextual `BENCH` |
| ***Apex Drop*** | `WASD` Move, `LShift` Sprint, `Space` Jump / Glider, `F` Fire, `Arrows` Aim, `R` Reload, `H` Medkit, `E` Loot, `1–4` Weapons, `Esc`/`P` Pause *(Fixed)* | `LMB` Fire, Hold `RMB` + Drag Aim | *Not wired yet* | Touch pad `FWD`/`BACK`/`L`/`R` + `FIRE`/`JUMP`/`RELOAD`/`MED` buttons + right-side drag look |

---

## 10. How to Create a New Game with Forge

The snippet below creates a minimal Vulkan PBR application with an animated, lit, textured rotating metallic cube orbiting above a checkerboard grid floor, using exact current public headers (`forge::platform`, `forge::core`, `forge::rhi`, `forge::assets`, `forge::render`).

### Step 1: CMake Target (`my_game/CMakeLists.txt`)

Link against Forge's runtime libraries cleanly (no editor/ImGui dependencies):

```cmake
add_executable(my_forge_game src/main.cpp)

target_link_libraries(my_forge_game
    PRIVATE
        forge::render
        forge::assets
        forge::rhi
        forge::core
        forge::platform
)

forge_set_compiler_warnings(my_forge_game)
```

*(Register via `add_subdirectory(my_game)` in root `CMakeLists.txt`, or consume Forge libraries inside your build tree.)*

### Step 2: Entry Point (`my_game/src/main.cpp`)

```cpp
#include "forge/assets/SceneSerializer.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/Log.hpp"
#include "forge/core/Math.hpp"
#include "forge/core/Profiler.hpp"
#include "forge/platform/Input.hpp"
#include "forge/platform/Window.hpp"
#include "forge/render/Renderer.hpp"
#include "forge/rhi/RhiDevice.hpp"

#include <cmath>

int main() {
    forge::core::Log::Init();

    forge::platform::PlatformContext platform;
    if (!platform.IsValid()) {
        return 1;
    }

    forge::platform::Window window({"My Forge Game", 1280, 720, true, true, true});
    if (!window.IsValid()) {
        return 1;
    }

    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, &window);
    if (!device) {
        return 1;
    }
    auto swapchain = device->CreateSwapchain(&window);
    auto cmd = device->CreateCommandList();

    forge::render::Renderer renderer;
    if (!renderer.Init(device.get(), swapchain->GetFormat())) {
        return 1;
    }

    forge::ecs::Registry registry;

    // 1. Primary Camera
    {
        auto cam = registry.Create();
        forge::math::Transform t;
        t.position = {0.0f, 2.2f, 5.2f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.35f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(cam, t);
        registry.Emplace<forge::assets::CameraComponent>(
            cam, forge::assets::CameraComponent{70.0f, 0.08f, 200.0f, true});
    }

    // 2. Sunlight (Directional Light w/ CSM Shadows)
    {
        auto sun = registry.Create();
        forge::math::Transform t;
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.45f, -0.80f, -0.35f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(sun, t);
        registry.Emplace<forge::assets::LightComponent>(
            sun, forge::assets::LightComponent{forge::assets::LightType::Directional,
                                               {1.0f, 0.96f, 0.90f}, 3.4f});
    }

    // 3. Textured Ground Floor
    {
        auto floorEnt = registry.Create();
        registry.Emplace<forge::math::Transform>(floorEnt, forge::math::Transform{{0.0f, -0.6f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        mr.castShadow = false;
        registry.Emplace<forge::assets::MeshRendererComponent>(floorEnt, mr);
    }

    // 4. Moving, Lit, Textured Metallic Cube
    const auto cubeEnt = registry.Create();
    {
        registry.Emplace<forge::math::Transform>(cubeEnt, forge::math::Transform{{0.0f, 0.6f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:cube";
        mr.materialPreset = "metal_plate";
        mr.baseColor = {0.95f, 0.85f, 0.70f, 1.0f};
        mr.metallic = 0.85f;
        mr.roughness = 0.25f;
        registry.Emplace<forge::assets::MeshRendererComponent>(cubeEnt, mr);
    }

    forge::platform::InputState input;
    forge::core::FrameTimer timer;
    float elapsed = 0.0f;

    while (window.PollEvents(input)) {
        if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
            break;
        }
        const float dt = timer.Tick();
        elapsed += dt;

        // Animate cube orbit + spin; WASD can also nudge X/Z directly
        auto& tr = registry.Get<forge::math::Transform>(cubeEnt);
        tr.position = {std::cos(elapsed) * 1.4f, 0.65f + std::sin(elapsed * 2.0f) * 0.25f,
                       std::sin(elapsed) * 1.4f};
        tr.rotation = glm::angleAxis(elapsed * 1.1f, glm::normalize(forge::math::Vec3(0.3f, 1.0f, 0.2f)));

        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), registry);
        cmd->End();
        device->Submit(cmd.get(), swapchain.get());
    }

    device->WaitIdle();
    renderer.Shutdown();
    forge::core::Log::Shutdown();
    return 0;
}
```

---

## 11. Editor Guide

See the dedicated manual at [docs/EDITOR_GUIDE.md](docs/EDITOR_GUIDE.md). Summary of verified capabilities in `forge_editor`:

- **Viewport Navigation**: Smooth damped `ViewportCamera` supporting **Fly** (`RMB + WASD` + `E/Q`, Wheel adjusts fly speed), **Orbit** (`Alt + LMB`), **Pan** (`MMB`), **Zoom** (Mouse Wheel), and **Focus** (`F` on selected entity).
- **Entity Selection & Gizmos**: `LMB` viewport click queries `Renderer::PickEntityAtPixel` via the GPU Entity ID render target, highlighting the object with an orange selection outline; `ImGuizmo` manipulates **Translate (`W`)**, **Rotate (`E`)**, **Scale (`R`)**, and **World / Local (`X`)** with optional snapping.
- **Scene Hierarchy & Inspector**: Create entities (`+ Add`), duplicate (`Ctrl+D`), rename, delete, or drag-and-drop reparent entities. Inspector edits `TagComponent`, `Transform`, PBR materials (`albedo`, `normal`, `metallic`, `roughness`, `ao`, `uvScale`, `castShadow`), `LightComponent`, `CameraComponent`, 6-preset `ParticleEmitterComponent`, `AudioSourceComponent` preview, `SkinnedAnimatorComponent` toggle, and **Save As Prefab**.
- **Asset Browser & Tilemap / Audio Panels**: Drag `.gltf` or `.fprefab.json` assets directly into the viewport to instantiate them; test buses/waveforms in **Audio Mixer**; edit 2D grids in **Tilemap Editor**.
- **Play-In-Editor (PIE) & Undo/Redo**: **Play / Pause / Stop** captures a full JSON + live component snapshot before simulating Jolt physics, animation, and 3D audio, then restores cleanly on Stop. **`UndoStack`** (`Ctrl+Z` / `Ctrl+Y`) reverts transform and hierarchy operations.
- **Target Export**: **Profiler & Export** stages `assets/main.fscene.json`, `forge_export.json`, and target build script / Android manifest for **Windows**, **Linux**, **MacOS**, or **AndroidAPK**. *(Note: TargetExporter scaffolds build files/assets; invoke CMake/Gradle to compile standalone executables.)*

---

## 12. The Five Games

### Game 1: *Peak Climber* ([Design Doc](docs/games/01_peak_climber.md))
- **Concept**: 2D Box2D physics hill-climbing racer inspired by *Hill Climb Racing*.
- **How to Play**: Drive across undulating terrain chunks, manage pitch mid-air to land wheels-down, grab fuel canisters before running dry, collect coins, pull flips/wheelies/airtime tricks for bonuses, and upgrade your fleet in the Garage.
- **Controls**: `D`/`Right`/`W` Gas + Nose Up, `A`/`Left`/`S` Brake + Nose Down, `R` Quick Restart, `Esc`/`P` Pause (or click/touch `BRAKE` & `GAS` HUD pedals).
- **Features Implemented**: 4 vehicles (*Trail Buggy*, *Dune Quad*, *Rally Coupe*, *Lunar Rover*), 4 stages (*Emerald Hills*, *Redrock Canyon*, *Frostbite Pass*, *Crater Zero*), `120 Hz` Box2D wheel suspension + neck crash detection + interpolated render poses, 4x5 Garage upgrades, native `Roboto-Medium` HUD with RPM/KM/H dials, `SaveSystem` persistence, procedural WAVs.
- **Known Issues**: Queued for Item 7 art/control remediation (`PARTIAL` in `AUDIT.md`); uses fixed inputs without `InputMapper` gamepad/rebind integration yet.

### Game 2: *Metro Dash* ([Design Doc](docs/games/02_metro_dash.md))
- **Concept**: 3D 3-lane endless runner inspired by *Subway Surfers*.
- **How to Play**: Sprint along `-Z` railway tracks dodging stationary/express trains and low/high barriers, mount yellow ramps onto boxcar roofs, grab coins and power-ups, trigger hoverboard crash shields, and outlast the chaser guard.
- **Controls**: `A`/`Left` & `D`/`Right` (or Swipe Left/Right) Switch Lane, `W`/`Up`/`Space` (or Swipe Up) Jump, `S`/`Down` (or Swipe Down) Roll / Fast-Fall, `E`/`B`/`LShift` Hoverboard, `Esc`/`P` Pause.
- **Features Implemented**: Infinite `-Z` 3-lane track streaming, 4 14-bone GPU-skinned runners (*Alex*, *Nova*, *Volt*, *Auric*), ramp-to-roof height transition, 4 upgradable power-ups (*Coin Magnet*, *Twin Jetpack*, *Spring Sneakers*, *2X Multiplier*), Hoverboard shield + shatter, Chaser Guard stumble state, Crew & Power-Up Shop, 128 BPM synthwave BGM.
- **Known Issues**: Queued for Item 5 curved-world shader/character/animation remediation (`PARTIAL` in `AUDIT.md`); desktop lacks gamepad bindings until migrated to `InputMapper`.

### Game 3: *Hollowveil* ([Design Doc](docs/games/03_hollowveil.md))
- **Concept**: 2.5D subterranean Metroidvania inspired by *Hollow Knight*.
- **How to Play**: Explore four interconnected zones (*Ashen Crossroads*, *Fungal Grotto*, *Luminous Cistern*, *Sanctum Vault*), unlock movement relics (*Mantis Claw* wall-jump, *Monarch Wings* double-jump), pogo-bounce off spikes and foes with downward slashes, heal via Soul Focus at Benches, equip Charms, and defeat the *Warden of Hollowveil*.
- **Controls**: `A`/`D` Move, `W`/`Space`/`K` Jump, `J` / `LMB` 4-way Slash (`S+J` Pogo), `LShift`/`L` Shadow Dash, `H`/`U` Focus Heal, `E` Rest at Bench, `C` Charms, `Esc`/`P` Pause; scaled bottom touch pad/buttons on Android.
- **Features Implemented**: `144 x 42` zone tilemap, coyote time/jump buffering/pogo bounce/hit-stop, 4 relics & 4 Charms (*Longblade*, *Quickstrike*, *Soul Reservoir*, *Vanguard Shell*), multi-phase Warden boss fight, crystal point lights, Pale Shards shop & save persistence.
- **Known Issues**: Queued for Item 6 2D lighting/art/control remediation (`PARTIAL` in `AUDIT.md`).

### Game 4: *Blockforge* ([Design Doc](docs/games/04_blockforge.md))
- **Concept**: First-person infinite 3D voxel sandbox inspired by *Minecraft* (rebuilt end-to-end in Steps 1–4).
- **How to Play**: Explore four seeded biomes around your starter outpost gazebo, mine terrain with tiered pickaxes to collect physical 3D item drops, open your `2x2` pocket grid (`E`) or right-click a `3x3` Crafting Table to craft tools/blocks, survive nocturnal *CaveSlime* encounters, light caves with torches/campfires/glowstone, or toggle Fly mode (`F`) to build freely.
- **Controls**: Rebindable `WASD` + `Space` + `LShift` Sprint + captured Raw Mouse Look + `LMB`/`J` Mine/Attack + `RMB`/`K` Place/Use Crafting Table + `Q` (`Ctrl+Q` stack) Drop Item + `1–9` Hotbar + `E`/`C` Inventory & `2x2` Crafting + `F` Fly + `F5` Sky Time + `Esc` Pause/Settings. Gamepad + Android multi-touch virtual stick/look supported.
- **Features Implemented**:
  - `16 x 48 x 16` async multi-threaded `3x3` greedy meshing (`JobSystem`) + seamless cross-chunk border rebuilds.
  - `0..15` sunlight & warm torch/campfire/glowstone BFS propagation + 4-corner smooth AO + quad diagonal flip.
  - `Texture2DArray` (`28` `16x16` pixel-art tiles, `NEAREST` mag, sRGB mipmapped min), translucent sorted `Water`, cutout A2C foliage, procedural sky dome + day/sunset/night cycle + horizon fog.
  - `36`-slot (`3x9` + `1x9` hotbar) drag-drop/RMB-split/Shift-transfer inventory, `2x2` pocket & `3x3` Crafting Table + Recipe Book (`14` recipes), 3D spinning/bobbing drops with magnet pickup, pickaxe durability (`Wood..Diamond`), `-Z`-aligned `MeadowSheep` & `CaveSlime` mobs, and 3-slot persistent world saves.
- **Known Issues**:
  - Runtime `viewDistance` radius is capped at `2..5` chunks (`5x5..11x11` chunks; not `16+`).
  - Modified chunk saves use JSON (`blockforge.json`) without RLE/zlib region compression.
  - Weather precipitation particles (`Rain`/`Snow`) are **MISSING**.
  - On-device Android runtime execution is **UNVERIFIED**.

### Game 5: *Apex Drop* ([Design Doc](docs/games/05_apex_drop.md))
- **Concept**: Third-person 3D island battle-royale shooter inspired by *Free Fire*.
- **How to Play**: Drop from the air onto a `180 x 180 m` tropical island via parachute/glider, loot weapons/ammo/armor vests/medkits in watchtowers and warehouses, fight 15 bots (or join LAN UDP matches) while staying inside the shrinking electric-blue storm barrier.
- **Controls**: `WASD` Move, `LShift` Sprint, `Space` Jump / Open Glider, `LMB` / `F` Fire, `RMB + Drag` or `Arrows` Aim, `R` Reload, `E` Loot, `H` Medkit, `1–4` Weapons, `Esc`/`P` Pause; bottom touch pads + right-half look drag on mobile.
- **Features Implemented**: `180 x 180 m` heightfield island, watchtowers/warehouses/crates/palm groves, parachute/glider drop, 4 weapon classes (*Pistol*, *Viper SMG*, *Apex AR-15*, *Breacher SG*), shrinking storm dome, minimap, killfeed, 15 `GridPathfinder` AI bots, and `forge_net` non-blocking UDP LAN Host/Client sync.
- **Known Issues**: Queued next for Item 4 (`PARTIAL` in `AUDIT.md`): 3D Recast/Detour navmesh is **MISSING** (uses 2D `GridPathfinder`), relative mouse capture (`ThirdPersonCamera`), shoulder-swap, and polished combat/HUD remain to be integrated from Step 3.

---

## 13. Testing, Sanitizers & Profiling

### Unit & Golden-Image Integration Tests (`47` CTest Cases)

Tests live in `tests/unit/` (36 Catch2 unit tests covering math, Reversed-Z, allocators, ECS, job system, input mapping, multi-touch swipes, CharacterMotor, cameras, particles, physics 2D/3D, audio, Lua/C++ hot-reload, UDP loopback networking, editor undo/export/prefabs, and game simulations) and `tests/integration/` (11 headless Vulkan golden-image & regression renders):

```powershell
# Run all 47 tests via CTest preset
ctest --preset windows-msvc --output-on-failure

# Run Catch2 executables directly with tag filtering
.\build\windows-msvc\tests\unit\forge_unit_tests.exe "[blockforge]"
.\build\windows-msvc\tests\integration\forge_integration_tests.exe "[diagnosis][step2]"
```

*(Golden renders write images directly under `docs/evidence/` for regression inspection.)*

### Sanitizer Builds (`ASan` / `UBSan` / `TSan`)

Configured via [cmake/Sanitizers.cmake](cmake/Sanitizers.cmake) (`FORGE_ENABLE_ASAN`, `FORGE_ENABLE_UBSAN`, `FORGE_ENABLE_TSAN`):

```bash
# Linux Clang ASan + UBSan preset (UNVERIFIED locally; run in CI on ubuntu-24.04)
cmake --preset linux-clang-asan
cmake --build --preset linux-clang-asan
ctest --preset linux-clang-asan --output-on-failure

# Windows MSVC ASan option (explicit flag, requires MSVC ASan runtime installed)
cmake -B build/win-asan -G Ninja -DFORGE_ENABLE_ASAN=ON ...
```

### Frame Profiling (`--profile-out`)

Every game binary supports deterministic scripted capture and CSV telemetry export:

```powershell
# Example: capture 120 steady scripted gameplay frames cleanly to CSV (without PNG stall overhead)
.\build\windows-msvc\games\blockforge\forge_blockforge.exe --frames 120 --script-play --profile-out blockforge_prof.csv
.\build\windows-msvc\games\peak_climber\forge_peak_climber.exe --frames 120 --script-drive --profile-out peak_prof.csv
.\build\windows-msvc\games\metro_dash\forge_metro_dash.exe --frames 120 --script-run --profile-out metro_prof.csv
.\build\windows-msvc\games\hollowveil\forge_hollowveil.exe --frames 120 --script-play --profile-out hollow_prof.csv
.\build\windows-msvc\games\apex_drop\forge_apex_drop.exe --frames 120 --script-play --profile-out apex_prof.csv
```

*(`Blockforge` outputs `frame,fps,update_ms,render_ms,draw_calls,triangles`; the other 4 games output `frame,render_ms,draw_calls,triangles`.)*

---

## 14. Performance Benchmarks

### Test Hardware & Measurement Method
- **Host System**: Windows 11 Home (`10.0.26200`), **12th Gen Intel Core i5-12450H** (8 cores / 12 threads), **23.7 GB RAM**.
- **Vulkan GPU Enumeration (`vulkaninfo`)**: Dual-GPU laptop exposing `GPU0 = Intel(R) UHD Graphics` (`Driver 31.0.101.4502`) and `GPU1 = NVIDIA GeForce RTX 3050 Laptop GPU` (`Driver 592.82.0.0`). Note that `VulkanDevice::SelectPhysicalDevice()` selects the first enumerated adapter (`GPU0`), so these numbers reflect integrated graphics unless overridden in OS graphics preferences.
- **Measurement Method (`2026-12-08`, `windows-msvc` `RelWithDebInfo` build, `1280x720`)**: Executed each binary for `120` scripted frames (`90` for `forge_editor`) with `--profile-out` (excluding initial 2 warmup/upload frames; no per-frame PNG dumps), sampling OS Peak Working Set memory (`WorkingSet64` at 100 ms intervals) alongside `PROFILE.md` baseline records.

| Application | Workload (`1280x720`) | Avg `render_ms` (Steady `N=118`) | P95 `render_ms` | Measured Wall-Clock FPS | Draw Calls / Tris | Peak Working Set RAM | Notes / Full Profile |
|---|---|---|---|---|---|---|---|
| **Forge Editor** (`forge_editor`) | Showcase Scene (`--script-demo`, `90` frames) | — | — | `99.3 FPS` (`10.07 ms` viewport HUD) | `107` / `78,716` (`485` particles) | `468.2 MB` | Includes Dear ImGui + offscreen 3D viewport + live audio |
| ***Peak Climber*** | Emerald Hills driving (`--script-drive`) | `8.24 ms` | `9.02 ms` | *(Baseline `6.71 ms` render avg)* | `242` / `41,577` | `423.6 MB` | [Peak Climber PROFILE.md](docs/evidence/games/peak_climber/PROFILE.md) |
| ***Metro Dash*** | 3-lane track run (`--script-run`) | `9.87 ms` | `10.60 ms` | *(Baseline `6.68 ms` render avg)* | `425` / `60,551` | `423.9 MB` | [Metro Dash PROFILE.md](docs/evidence/games/metro_dash/PROFILE.md) |
| ***Hollowveil*** | Cavern gameplay (`--script-play`) | `9.08 ms` | `10.90 ms` | *(Baseline `6.72 ms` render avg)* | `109` / `57,861` | `425.9 MB` | [Hollowveil PROFILE.md](docs/evidence/games/hollowveil/PROFILE.md) |
| ***Blockforge*** | 49-chunk voxel outpost + 4x MSAA + Sky (`--script-play`) | `10.87 ms` *(90-fr run: `9.01 ms`)* | `14.01 ms` *(90-fr: `9.93 ms`)* | **`95.1 FPS`** *(90-fr: **`113.8 FPS`**)* | `354` / `386,745` | `420.5 MB` | [Blockforge PROFILE.md](docs/evidence/games/blockforge/PROFILE.md) *(drops to `44.9–50.5 FPS` during synchronous PNG capture in `profile_live.csv`)* |
| ***Apex Drop*** | Tropical island + bots (`--script-play`) | `7.84 ms` | `8.68 ms` | *(Baseline `6.74 ms` render avg)* | `316` / `116,101` | `423.0 MB` | [Apex Drop PROFILE.md](docs/evidence/games/apex_drop/PROFILE.md) |

*(Note: `forge_peak_climber`, `forge_metro_dash`, `forge_hollowveil`, and `forge_apex_drop` record `render_ms` per frame without a separate wall-clock `fps` column; only `forge_blockforge` logs wall-clock `fps` directly into its CSV.)*

---

## 15. Known Issues & Limitations

- **Linux & macOS Unverified Locally**: `linux-gcc`, `linux-clang-asan`, and `macos` presets are configured via GitHub Actions workflows, not yet executed locally on Linux or macOS machines. macOS requires the external LunarG Vulkan SDK / **MoltenVK**.
- **Android Runtime Launch Unverified**: All five `arm64-v8a` APKs assemble cleanly, but none have been installed or executed on a physical Android device or emulator in this environment.
- **No OpenGL ES 3.0 Fallback (`MISSING`)**: `BackendType::OpenGLES3` exists only as a stub enum; Android devices must support Vulkan 1.1+ / API 28+.
- **No 3D Navmesh (`MISSING`)**: `Recast/Detour` is not yet integrated; *Apex Drop* bots navigate via 2D A* `GridPathfinder`.
- **Hybrid-GPU Adapter Selection**: `VulkanDevice::SelectPhysicalDevice()` chooses the first enumerated Vulkan physical device (`GPU0`) without scoring discrete vs. integrated GPUs.
- **Games 1–3 & 5 Await Per-Game Upgrades**: *Peak Climber*, *Metro Dash*, *Hollowveil*, and *Apex Drop* still rely on Phase 5 direct input polling in `MainApp.cpp` and await Item 4–7 Step 3 `InputMapper`/`LookController` integration, art upgrades, and visual re-verification.
- **Blockforge Gaps**: Runtime chunk view radius capped (`2..5`), JSON chunk save format without binary region compression, and weather precipitation particles (`MISSING`).
- **Doxygen HTML Generation**: `doxygen` was not installed on the Windows test machine (`winget` install returned exit code 1); API docs in [docs/ENGINE_API.md](docs/ENGINE_API.md) were authored directly from `engine/*/include/` headers.
- **`TargetExporter` Staging Only**: The editor exporter emits scenes, `forge_export.json`, and build helper scripts / Android manifests rather than compiling self-contained release binaries directly inside the editor process.

---

## 16. Roadmap

Tracked in [docs/PLAN.md](docs/PLAN.md), [docs/AUDIT.md](docs/AUDIT.md), and [docs/PROGRESS.md](docs/PROGRESS.md):

1. **Item 4 — *Apex Drop* Upgrade**: Integrate `Recast & Detour` 3D navmesh, `ThirdPersonCamera` wall-collision/aim-zoom/shoulder-swap, raw mouse capture, upgraded character/island art, and LAN play verification.
2. **Item 5 — *Metro Dash* Upgrade**: Migrate controls to `VirtualTouchController` + `InputMapper` rebinds, add curved-world shader horizon option and refined runner animations/visuals.
3. **Item 6 — *Hollowveil* Upgrade**: Upgrade 2D lighting/atmosphere, environment silhouette layers, boss VFX, and Step 3 `CharacterMotor` / `InputBuffer` sharing.
4. **Item 7 — *Peak Climber* Upgrade**: Add gamepad/rebindable `InputMapper` support, terrain/chassis detail pass, and updated evidence captures.
5. **Engine Hardening (Phase 6)**:
   - Discrete GPU priority scoring in `VulkanDevice::SelectPhysicalDevice()`.
   - Binary compressed chunk region saves + precipitation weather + wider view-distance in *Blockforge*.
   - Optional OpenGL ES 3.0 backend for non-Vulkan Android/headless targets.
   - Multi-platform hardware validation (Linux X11/Wayland, macOS MoltenVK, physical Android devices, ASan/TSan soak runs).

---

## 17. Third-Party Libraries & Asset Credits

All third-party libraries use permissive licenses (MIT, BSD, Zlib, Apache-2.0, BSL-1.0, MIT-0/Unlicense, or Public Domain). Full dependency matrix, planned/unlinked library clarifications (`glad`, `Recast/Detour`, `ENet`, `MoltenVK`), and asset provenance are maintained in **[THIRD_PARTY.md](THIRD_PARTY.md)**:

- **Runtime & Engine (`vcpkg.json`)**: `sdl3[vulkan]` (Zlib), `vulkan-headers` (Apache-2.0), `volk` (MIT), `vulkan-memory-allocator` (MIT), `glm` (MIT), `entt` (MIT), `spdlog` (MIT), `nlohmann-json` (MIT), `cgltf` (MIT), `stb` (MIT / Public Domain), `box2d` v3 (MIT), `miniaudio` (MIT-0 / Unlicense).
- **Optional Feature Dependencies**: `imgui[docking-experimental,sdl3-binding]` & `imguizmo` (MIT, Editor), `lua` & `sol2` (MIT, Scripting), `joltphysics` (MIT, 3D Physics), `catch2` v3 (BSL-1.0, Tests).
- **Bundled Fonts**: `Roboto-Medium.ttf` and `Cousine-Regular.ttf` (**Apache-2.0**) under `assets/fonts/` and `editor/assets/fonts/`.
- **Engine & Game Assets**: All textures (including Blockforge's 28 `16x16` block tiles and 512x512 game PBR surfaces), meshes, procedural `forge_visor.gltf`, and synthesized WAV/PCM audio clips are 100% original procedural assets generated within this repository.

---

## 18. Disclaimer

All five games included in this repository (**Peak Climber**, **Metro Dash**, **Hollowveil**, **Blockforge**, and **Apex Drop**) are **original works** written from scratch using custom code and original procedural/permissive assets. While they are inspired by the gameplay genres of well-known titles (*Hill Climb Racing*, *Subway Surfers*, *Hollow Knight*, *Minecraft*, and *Free Fire*), this project uses **no copyrighted assets, proprietary source code, trademarks, names, or logos** from those titles and is **not affiliated with, endorsed by, or associated with** their creators or publishers.

---

## 19. Contributing, Code Style & License

- **Contributing Guide**: See **[CONTRIBUTING.md](CONTRIBUTING.md)** (and [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md)).
- **Code Style & Analysis**: C++20, RAII everywhere (zero raw owning `new`/`delete`), `/W4 /WX` & `-Wall -Wextra -Werror`, formatted with **[.clang-format](.clang-format)** (LLVM base, 4-space indent, 100-col limit) and checked with **[.clang-tidy](.clang-tidy)**.
- **Additional Documentation**:
  - [CHANGELOG.md](CHANGELOG.md)
  - [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
  - [docs/AUDIT.md](docs/AUDIT.md)
  - [docs/VISUAL_DIAGNOSIS.md](docs/VISUAL_DIAGNOSIS.md)
  - [docs/CONTROLS_AND_FEEL.md](docs/CONTROLS_AND_FEEL.md)
  - [docs/EDITOR_GUIDE.md](docs/EDITOR_GUIDE.md)
  - [docs/ENGINE_API.md](docs/ENGINE_API.md)
- **License**: Released under the **[MIT License](LICENSE)** (Copyright © 2026 Yash Kapoor).

---

### Verification Log

- **Clean-Clone Windows Verification (`2026-12-08`)**:
  - **Source Tested**: Clean local `git clone` of commit `8072e37` into `%TEMP%\ForgeCleanVerify`.
  - **Environment**: Microsoft Windows 11 Home (`10.0.26200`), Visual Studio 2026 (`MSVC 14.51.36231` / `19.51.36248` x64), CMake `4.3.1-msvc1`, Ninja `1.13.2`, Visual Studio bundled `vcpkg` (`22` manifest/transitive packages restored), 12th Gen Intel Core i5-12450H, 23.7 GB RAM, Intel UHD Graphics (`GPU0`) / NVIDIA GeForce RTX 3050 Laptop GPU (`GPU1`).
  - **Verified Commands & Results**:
    - `cmake --preset windows-msvc` -> OK (`vcpkg` restored 22 packages)
    - `cmake --build --preset windows-msvc` -> OK (zero warnings under `/W4 /WX`)
    - `ctest --preset windows-msvc --output-on-failure` -> **100% tests passed, 0 tests failed out of 47** (`18.79 s`)
    - `forge_editor.exe --frames 10` and all 5 game executables (`--frames 10`) -> Exited cleanly (`0`)
    - Section 10 `my_forge_game` (`CMakeLists.txt` + `src/main.cpp`) -> Compiled and linked cleanly (`my_forge_game.exe`) under `/W4 /WX`
- **Android Cross-Compile Verification (`2026-12-08`)**:
  - `cmake --preset android-arm64`, `cmake --build --preset android-arm64`, and Gradle `8.12` `:blockforge:assembleDebug` built `android/blockforge/build/outputs/apk/debug/blockforge-debug.apk` (`11,487,241` bytes), alongside previously assembled APKs for the other 4 games. **On-device Android runtime launch is UNVERIFIED.**
- **Linux & macOS Verification**: **UNVERIFIED LOCALLY** (configured only in `.github/workflows/ci-desktop.yml`).
