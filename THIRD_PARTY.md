# Third-Party Dependencies & License Audit

All third-party libraries used by **Forge** are permissively licensed (MIT, BSD, Zlib, Apache-2.0, BSL-1.0, or Public Domain/Unlicense). No GPL/LGPL/AGPL dependencies are permitted in the runtime or editor.

## Active Dependencies (`vcpkg.json` + Bundled Fonts)

| Library | Category | License | Integration | Purpose |
|---|---|---|---|---|
| **SDL3** | Platform | Zlib | vcpkg (`sdl3[vulkan]`) | Windowing, input (KB/mouse/gamepad/touch), Android `GameActivity`, filesystem paths |
| **Vulkan-Headers / Volk** | RHI | Apache-2.0 / MIT | vcpkg (`vulkan-headers`, `volk`) | Vulkan API headers and dynamic loader |
| **VulkanMemoryAllocator (VMA)** | RHI | MIT | vcpkg (`vulkan-memory-allocator`) | GPU memory allocation for Vulkan |
| **glm** | Math | MIT (Happy Bunny) | vcpkg (`glm`) | Vectors, matrices, quaternions, Reversed-Z projections |
| **EnTT** | ECS | MIT | vcpkg (`entt`) | Sparse-set entity-component-system registry |
| **spdlog** | Logging | MIT | vcpkg (`spdlog`) | Fast structured logging with rotating file & console sinks |
| **nlohmann/json** | Serialization | MIT | vcpkg (`nlohmann-json`) | Versioned scene, prefab, config, save, and export serialization |
| **cgltf** | Assets | MIT | vcpkg (`cgltf`) | glTF 2.0 / GLB 3D mesh, material, skeleton, and animation importer |
| **stb** (`stb_image`, `stb_truetype`, `stb_image_write`) | Assets | MIT / Public Domain | vcpkg (`stb`) | PNG/JPG/TGA loading, TTF font rasterization, golden-image PNG output |
| **JoltPhysics** | Physics (3D) | MIT | vcpkg (`joltphysics`, `physics3d` feature) | 3D rigid-body physics, character controller, raycasts |
| **Box2D** (v3) | Physics (2D) | MIT | vcpkg (`box2d`) | 2D rigid-body physics, terrain chains, wheel/weld joints, sensors |
| **miniaudio** | Audio | MIT-0 / Unlicense | vcpkg (`miniaudio`) | Cross-platform audio device, multi-bus mixer, 2D/3D spatialization, WAV/OGG/MP3 decoding |
| **Lua** + **sol2** | Scripting (Optional) | MIT | vcpkg (`lua`, `sol2`, `scripting` feature) | Embedded Lua scripting bindings |
| **Dear ImGui** (docking) | Editor UI (Optional) | MIT | vcpkg (`imgui[docking-experimental,sdl3-binding]`, `editor` feature) | Editor docking UI, inspector, asset browser, profiler |
| **ImGuizmo** | Editor UI (Optional) | MIT | vcpkg (`imguizmo`, `editor` feature) | 3D viewport transform gizmos |
| **Roboto-Medium / Cousine-Regular** | Fonts | Apache-2.0 | Bundled in `assets/fonts/` & `editor/assets/fonts/` (via Dear ImGui `misc/fonts`) | Standalone game UI typography (`Roboto-Medium.ttf`) and editor UI/console fonts |
| **Catch2** (v3) | Testing (Optional) | BSL-1.0 | vcpkg (`catch2`, `tests` feature) | Unit and integration test framework |

> **Shader Tooling**: Shaders in `engine/render/shaders/` are compiled via Vulkan SDK `glslc` invoked by `scripts/compile_shaders.py` into C++ header SPIR-V arrays (`CompiledShaders.hpp`). On Android builds, `libc++_shared.so` and SDL3 Java bridge sources (`SDL3` android-project sources packaged under `android/shared_sdl_java/`) are included from the Android NDK / SDL3 release.

## Planned / Unused External Libraries (Not in `vcpkg.json`)

The entries below appear in early ADRs (`docs/ADR/`) or enum placeholders, **are not linked into any CMake target**, and **are not listed in `vcpkg.json`**:

| Library | Planned Role | Current Status |
|---|---|---|
| **MoltenVK** (Apache-2.0) | Vulkan-over-Metal translation on macOS | Required externally via LunarG Vulkan SDK / Homebrew for the unverified `macos` CI preset |
| **glad / OpenGL ES 3.0** (MIT) | `BackendType::OpenGLES3` fallback | **MISSING** — only Vulkan is implemented (`BackendType::OpenGLES3` falls back to Vulkan device creation) |
| **Recast & Detour** (Zlib) | 3D navmesh generation (`recastnavigation`) | **MISSING** — 3D navigation currently uses in-house 2D A* `forge::gameplay::GridPathfinder` |
| **ENet** (MIT) | Reliable/unreliable UDP transport (`ADR-0005`) | **SUPERSEDED** — `forge_net` implements cross-platform non-blocking UDP directly on Winsock2 / POSIX sockets |

## Original / Procedural Project Assets
- **Showcase & Game Procedural Assets**: All game geometry, `512x512` PBR terrain/surface materials, *Blockforge*'s `28` `16x16` block tiles and procedural mobs (`MeadowSheep`, `CaveSlime`), synthesized WAV/PCM sound effects and loops, and the showcase `forge_visor.gltf` asset under `editor/assets/models/` are original procedural works generated within this repository with no third-party copyrighted textures, models, names, or audio files.

> **Audit Policy**: Before adding any new dependency, its license must be verified against this table, declared in `vcpkg.json`, and recorded here.
