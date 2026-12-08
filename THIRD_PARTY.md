# Third-Party Dependencies & License Audit

All third-party libraries used by **Forge** are permissively licensed (MIT, BSD, Zlib, Apache-2.0, or Public Domain/Unlicense). No GPL/LGPL/AGPL dependencies are permitted in the runtime or editor.

| Library | Category | License | Integration | Purpose |
|---|---|---|---|---|
| **SDL3** | Platform | Zlib | vcpkg (`sdl3`) | Windowing, input (KB/mouse/gamepad/touch), Android GameActivity, VFS paths |
| **Vulkan-Headers / Volk** | RHI | Apache-2.0 / MIT | vcpkg (`vulkan-headers`, `volk`) | Vulkan 1.3 API headers and dynamic loader |
| **VulkanMemoryAllocator (VMA)** | RHI | MIT | vcpkg (`vulkan-memory-allocator`) | GPU memory allocation for Vulkan |
| **MoltenVK** | RHI (macOS) | Apache-2.0 | Vulkan SDK / vcpkg (`moltenvk`) | Vulkan-over-Metal translation on macOS |
| **glad** (GLES 3.0) | RHI (Fallback) | MIT | Generated / vendored | OpenGL ES 3.0 loader for Android fallback & headless CI |
| **glslang / SPIRV-Cross** | Shaders | BSD-3 / Apache-2.0 | vcpkg (`glslang`, `spirv-cross`) | GLSL → SPIR-V compilation & cross-compilation to GLSL ES / MSL |
| **glm** | Math | MIT (Happy Bunny) | vcpkg (`glm`) | Vectors, matrices, quaternions, projections |
| **EnTT** | ECS | MIT | vcpkg (`entt`) | Sparse-set entity-component-system registry |
| **spdlog** | Logging | MIT | vcpkg (`spdlog`) | Fast structured logging with rotating file & console sinks |
| **nlohmann/json** | Serialization | MIT | vcpkg (`nlohmann-json`) | Versioned scene, prefab, config, and asset metadata serialization |
| **cgltf** | Assets | MIT | vcpkg (`cgltf`) | glTF 2.0 / GLB 3D mesh, material, skeleton, and animation importer |
| **stb** (`stb_image`, `stb_truetype`, `stb_image_write`) | Assets | MIT / Public Domain | vcpkg (`stb`) | PNG/JPG/TGA loading, TTF font rasterization, golden-image PNG output |
| **JoltPhysics** | Physics (3D) | MIT | vcpkg (`joltphysics`) | 3D rigid-body physics, character controller, raycasts |
| **Box2D** (v3) | Physics (2D) | MIT | vcpkg (`box2d`) | 2D rigid-body physics, joints, sensors |
| **miniaudio** | Audio | MIT-0 / Unlicense | vcpkg (`miniaudio`) | Cross-platform audio device, mixer, 2D/3D spatialization, OGG/WAV decoding |
| **Recast & Detour** | Navigation | Zlib | vcpkg (`recastnavigation`) | 3D navmesh generation and pathfinding for AI bots |
| **ENet** | Networking | MIT | vcpkg (`enet`) | Reliable/unreliable UDP channels for Game 4 multiplayer |
| **Lua** + **sol2** | Scripting (Optional) | MIT | vcpkg (`lua`, `sol2`) | Embedded Lua 5.4 scripting bindings |
| **Dear ImGui** (docking) | Editor UI | MIT | vcpkg (`imgui[docking-experimental]`) | Editor docking UI, inspector, asset browser, profiler |
| **ImGuizmo** | Editor UI | MIT | vcpkg (`imguizmo`) | 3D/2D viewport transform gizmos |
| **Roboto-Medium / Cousine-Regular** | Editor Fonts | Apache-2.0 | `editor/assets/fonts/` (bundled via Dear ImGui `misc/fonts`) | Editor UI typography and monospace console font |
| **Catch2** (v3) | Testing | BSL-1.0 | vcpkg (`catch2`) | Unit and integration test framework |

## Original / Procedural Project Assets
- **Blockforge Pixel-Art Tiles & Audio (`games/blockforge/`)**: All 28 `16x16` block tile textures, `MeadowSheep` / `CaveSlime` procedural meshes, and synthesized PCM SFX/ambience (`BlockAudio.hpp`) are 100% original procedural assets generated at runtime with no external copyrighted textures or audio files.

> **Audit Policy**: Before adding any new dependency, its license must be verified against this table and recorded here.
