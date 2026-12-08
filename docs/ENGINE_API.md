# Forge Engine — Public API Reference (`engine/*/include/`)

> **Doxygen Status**: [Doxyfile](../Doxyfile) is configured (`PROJECT_NAME = "Forge Engine"`, `INPUT = engine`, `RECURSIVE = YES`, `OUTPUT_DIRECTORY = docs/doxygen`). Because `doxygen` was not installed in the Windows verification environment, this reference summarizes the public headers in `engine/*/include/` directly from source. To generate local HTML documentation when `doxygen` is installed:
> ```bash
> doxygen Doxyfile
> ```

---

## Module Overview

| CMake Target | Namespace | Public Header Directory | Core Responsibility |
|---|---|---|---|
| `forge::platform` | `forge::platform` | `engine/platform/include/forge/platform/` | SDL3 context, windows, raw mouse/gamepad/touch input, FS, DLLs, crash handler |
| `forge::core` | `forge::core`, `forge::math`, `forge::ecs` | `engine/core/include/forge/core/` | GLM math + Reversed-Z, `LinearAllocator`, `EnTT` `Registry`, `JobSystem`, `Log`, `FrameTimer` |
| `forge::rhi` | `forge::rhi` | `engine/rhi/include/forge/rhi/` | `IGpuDevice`, `ISwapchain`, `ICommandList`, `IBuffer`, `ITexture`, `IPipeline`, `VulkanDevice` |
| `forge::assets` | `forge::assets` | `engine/assets/include/forge/assets/` | `MeshData`, `TextureData`, `PbrMaterialAsset`, `GltfModelAsset`, `AssetManager`, `SceneSerializer` |
| `forge::render` | `forge::render` | `engine/render/include/forge/render/` | Forward+ PBR `Renderer`, `SpriteBatch2D`, `RenderCamera`, `RenderSettings`, `DebugViewMode` |
| `forge::physics` | `forge::physics` | `engine/physics/include/forge/physics/` | `PhysicsWorld2D` (Box2D v3) & `PhysicsWorld3D` (JoltPhysics, optional `FORGE_BUILD_PHYSICS3D`) |
| `forge::audio` | `forge::audio` | `engine/audio/include/forge/audio/` | `AudioEngine` (miniaudio multi-bus mixer, streaming, 3D spatial audio, PCM synth/WAV) |
| `forge::gameplay` | `forge::gameplay` | `engine/gameplay/include/forge/gameplay/` | `CharacterMotor`, `InputMapper`, `LookController`, `VirtualTouchController`, Cameras, Particles, Skinning, A*, Save, UI |
| `forge::net` | `forge::net` | `engine/net/include/forge/net/` | `LanSession` non-blocking UDP + `NetWorldPacket` / `ClientInputPacket` + `SnapshotBuffer` |
| `forge::scripting` | `forge::scripting` | `engine/scripting/include/forge/scripting/` | `IGameModule`, `HotReloadHost`, `LuaScriptEngine` (optional `FORGE_BUILD_SCRIPTING`) |

---

## 1. Platform Layer (`forge::platform`)

- **`Window.hpp`**:
  - `PlatformContext` (`IsValid()`) — owns SDL3 subsystem initialization.
  - `WindowDesc` (`title`, `width = 1280`, `height = 720`, `resizable`, `vulkan`, `highDpi`).
  - `Window` — `PollEvents(InputState&)`, `GetSize(w, h)`, `GetDrawableSize(w, h)`, `SetRelativeMouseMode(bool)`, `IsRelativeMouseMode()`, `HasFocus()`, `CreateVulkanSurface(...)`, `SetRawEventCallback(...)`.
- **`Input.hpp`**:
  - Enums `KeyCode`, `MouseButton`, `GamepadButton`, `GamepadAxis`; struct `TouchPoint` (`id`, `x`, `y`, `startX`, `startY`, `prevX`, `prevY`, `active`).
  - `InputState` — tracks key press/hold/release, mouse position, `AddRawMouseDelta(dx, dy)`, scroll wheel, connected gamepad buttons/axes, active touch points, and quit requests.
- **`FileSystem.hpp`**: `FileSystem` helpers (`WriteBinaryFile`, `WriteTextFile`, `ReadTextFile`, user pref/save directory lookup).
- **`DynamicLibrary.hpp`**: `DynamicLibrary` (`LoadLibraryW` / `dlopen` wrapper) + `InstallCrashHandler(crashLogDir)`.

---

## 2. Core Layer (`forge::core`, `forge::math`, `forge::ecs`)

- **`Math.hpp` (`forge::math`)**: Type aliases `Vec2`, `Vec3`, `Vec4`, `IVec2..IVec4`, `Mat3`, `Mat4`, `Quat`; `PerspectiveReversedZ(fovRad, aspect, nearZ, farZ)`, `Radians(...)`, `AABB`, `Ray`, and `Transform` (`position`, `rotation`, `scale`, `FromMatrix(...)`).
- **`Ecs.hpp` (`forge::ecs`)**: `Entity = entt::entity`, `kNullEntity`, and `Registry` wrapping `entt::registry` (`Create()`, `Destroy()`, `Emplace<T>()`, `Has<T>()`, `Get<T>()`, `Remove<T>()`, `View<T>()`, `Clear()`, `Raw()`).
- **`JobSystem.hpp`**: Work-stealing thread pool (`Submit(Fn)` returning `std::future`, `ParallelFor(count, batchSize, fn)`).
- **`Allocator.hpp`**: `LinearAllocator` scratch arena with aligned allocation and `Reset()`.
- **`Log.hpp` & `Profiler.hpp`**: `Log::Init(logFilePath)`, `Log::Shutdown()`, `FORGE_LOG_INFO/WARN/ERROR(...)`, buffered `LogEntry` list; `FrameTimer` (`Tick()` using `steady_clock`).

---

## 3. Render Hardware Interface (`forge::rhi`)

- **`RhiTypes.hpp`**: `BackendType`, `TextureFormat`, `BufferUsage`, `TextureUsage`, `ShaderStage`, `CullMode`, `CompareOp`, `BlendMode`, `PrimitiveTopology`, `VertexFormat`, `VertexLayout`, `BufferDesc`, `TextureDesc` (supports `mipLevels = 0` auto-mip chain, `isCubemap`, `magNearest`, `maxAnisotropy`, `isArray`, `arrayLayers`, `sampleCount`), `PipelineDesc` (SPIR-V spans, `wireframe`, `alphaToCoverage`, `sampleCount`, `hasResolve`), `ClearValue`.
- **`RhiDevice.hpp`**:
  - Interfaces: `IBuffer` (`Update`, `Unmap`), `ITexture`, `IPipeline`, `ISwapchain` (`Resize`, `GetFormat`), `ICommandList` (`Begin/End`, `BeginRenderPass/EndRenderPass`, `SetViewport`, `SetScissor`, `BindPipeline`, `BindVertexBuffer`, `BindIndexBuffer`, `BindUniformBuffer`, `BindStorageBuffer`, `BindTexture`, `PushConstants`, `Draw`, `DrawIndexed`, `CopyTextureToBuffer`, `CopyTexturePixelToBuffer`), `IGpuDevice` (`CreateSwapchain`, `CreateCommandList`, `Submit`, `WaitIdle`, `GetDeviceName`).
  - Factory: `CreateGpuDevice(BackendType::Vulkan, Window*)`.

---

## 4. Assets & Scene Serialization (`forge::assets`)

- **`AssetTypes.hpp`**: `Vertex`, `MeshData` (`kMagic = "FMSH"`, `RecalculateBounds()`, `ComputeTangents()`, `SaveCooked`, `LoadCooked`), `TextureData` (`kMagic = "FTEX"`, `SaveCooked`, `LoadCooked`), `PbrMaterialAsset` (`albedoTex`, `normalTex`, `metallicRoughnessTex`, `aoTex`, `emissiveTex`, `albedoArray`, `normalArray`, `pixelArtFilter`, `alphaCutout`), `GltfModelAsset`, `FontAtlasData`.
- **`AssetImporters.hpp`**: Procedural mesh builders (`CreateCubeMesh`, `CreateSphereMesh`, `CreatePlaneMesh`, `CreateCylinderMesh`), procedural PBR textures (`CreateProceduralMetalPlateMaterial`), padded tile UVs (`GeneratePaddedTileUv`), glTF 2.0 loader (`cgltf`), PNG read/write (`SavePngFile`), TTF font rasterizer.
- **`AssetManager.hpp`**: Async/cached `AssetManager` storing `MeshData` and `TextureData` (`ClearCache()`).
- **`SceneSerializer.hpp`**: Components `TagComponent`, `HierarchyComponent` (`SetEntityParent`, `ComputeWorldMatrix`), `MeshRendererComponent`, `LightComponent` (`Directional`, `Point`, `Spot`), `CameraComponent`; JSON serializer `SceneSerializer` (`kFormatVersion = 2`, `SaveToFile`, `LoadFromFile`, `SerializeToJson`, `DeserializeFromJson`).

---

## 5. Renderer & 2D Sprite Batcher (`forge::render`)

- **`Renderer.hpp`**:
  - `DebugViewMode`: Shader/overlay diagnostic views (wireframe, chunk borders, UVs, normals, light values, AO-only, atlas/tile index, depth, bounding boxes).
  - `RenderSettings`: `exposure`, `brightness`, `gamma`, `bloomIntensity`, `ssaoStrength`, `fogDensity`, `cameraFovDeg`, toggles (`enableShadows`, `enableSsao`, `enableBloom`, `enableMsaa`, `enableFxaa`, plus debug flags disabled unless `SetDebugOverlayCapable(true)` is set).
  - `Renderer`: `Init(IGpuDevice*, outputFormat)`, `GetOrCreateMesh`, `UploadMesh`, `GetOrCreateMaterial`, `UploadMaterial`, `UploadTexture`, `UploadTextureArray`, `UploadFontTexture`, `SetBoneMatrices`, `RenderScene(...)`.
  - `SpriteBatch2D`: `Clear`, `SetLogicalSize`, `DrawQuad`, `DrawQuadRotated`, `DrawCircle`, `DrawRing`, `DrawLine`, `DrawRectOutline`, `DrawText`.

---

## 6. Physics (`forge::physics`)

- **`Physics2D.hpp`**: `PhysicsWorld2D` (Box2D v3) with `RigidBody2DComponent`, `BoxCollider2DComponent`, `CircleCollider2DComponent`, `TerrainChainHandle`, `WheelJointDesc`, `CreateTerrainChain`, `CreateWheelJoint`, `CreateWeldJoint`, velocity/force/torque mutators, and 2D raycasts (`RaycastHit2D`).
- **`Physics3D.hpp`**: `PhysicsWorld3D` (JoltPhysics, compiled when `FORGE_BUILD_PHYSICS3D=ON`) with `RigidBody3DComponent`, `BoxCollider3DComponent`, `SphereCollider3DComponent`, `CharacterController3DComponent` (`acceleration`, `deceleration`, `airControl`, `coyoteTimeSec`, `jumpBufferSec`, `maxSlopeDeg`), and 3D raycasts (`RaycastHit3D`).

---

## 7. Audio (`forge::audio`)

- **`AudioEngine.hpp`**:
  - `AudioBus` (`Master`, `Music`, `SFX`, `UI`), `AudioSourceComponent`, and `AudioEngine` (`Init(offlineRender)`, `SetMasterVolume`, `SetBusVolume`, `SetListener`, `PlayOneShot`, `PlayMusic`, `StopMusic`, `PlaySpatial`, `UpdateSpatialSource`, `StopSource`, `PlayPcmBuffer`, `ReadMixedOutputFrames`).
  - Procedural audio helpers: `GenerateToneSamples`, `GenerateSynthLoopSamples`, `SaveWavFile`, `LoadWaveformPreview`.

---

## 8. Gameplay Toolkits (`forge::gameplay`)

- **`InputMapping.hpp`**: `DeadZoneConfig`, `LookConfig`, `TouchControlsConfig`, `LookController` (raw unaccelerated mouse look + pitch clamp + optional smoothing), `VirtualTouchController` (multi-touch stick + right-side look + buffered swipes), `InputBuffer`, and `InputMapper` (`BindAction`, `BindMouseAction`, `BindGamepadAction`, `BindTriggerAction`, `RebindPrimaryKey`, `SerializeBindingsJson`).
- **`CharacterMotor.hpp`**: `FixedTimestepLoop` (`Advance`, `Alpha()`) + `CharacterMotor` (`CharacterMotorConfig` with coyote time, jump buffer, step-up height, slope slide, zero-stick wall slide via `CharacterWorldQuery`).
- **`GameCameras.hpp`**: `FirstPersonCamera`, `ThirdPersonCamera` (ray-probed collision avoidance, shoulder swap, aim-zoom), `RunnerCamera`.
- **`GameSettings.hpp` & `UiToolkit.hpp`**: Settings persistence + `UiToolkit` widgets (`DrawPanel`, `DrawButton`, `DrawSlider`, `DrawToggle`, `DrawStepper`, `DrawSettingsMenu`, `DrawVirtualStickOverlay`).
- **`Particles.hpp`**: `ParticleEmitterComponent` + `ParticleSystem` (`ApplyPreset` for 6 presets, `EmitBurst`, `Update` with `JobSystem`, `BuildRenderBatch`, `Render2D`).
- **`Animation.hpp`**: `SkinnedAnimatorComponent` + `AnimationSystem` (`CreateProceduralSkinnedCharacter`, `Update`).
- **`Pathfinding.hpp`**, **`SaveSystem.hpp`**, **`Localization.hpp`**: 2D A* `GridPathfinder`, `SaveSystem` (`SaveSlot`, `LoadSlot`), `Localization` string tables.

---

## 9. Networking (`forge::net`) & Scripting (`forge::scripting`)

- **`NetSession.hpp`**: `ActorSnapshotState`, `NetWorldPacket`, `ClientInputPacket`, `SnapshotBuffer` (`PushSnapshot`, `SampleInterpolated` w/ `100 ms` buffer), `LanSession` (`StartHost`, `ConnectClient`, `BroadcastSnapshot`, `SendInput`, `PollPackets` over Winsock2/POSIX non-blocking UDP).
- **`ScriptHost.hpp`**: `IGameModule` + `HotReloadHost` (C++ dynamic library timestamp hot-reload) and `LuaScriptEngine` (`ExecuteString`, `ExecuteFile`, `CallGlobalFloat`).
