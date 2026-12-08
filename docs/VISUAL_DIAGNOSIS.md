# Visual Diagnosis & Engine-Level Rendering Fixes (Steps 1–2)

> **Scope**: Step 1 engine/game visual diagnosis via `DebugViewMode` and Step 2 engine-level rendering fixes (`forge_core`, `forge_rhi`, `forge_assets`, `forge_render`, shaders, and camera projections). No game-specific features or per-game gameplay/meshing rewrites were added in this pass; remaining game-specific items are isolated and tracked for sequential Items 2–7.

---

## 1. Engine Debug View & Diagnostic Infrastructure

Implemented `forge::render::DebugViewMode` (`Renderer.hpp` / `Renderer.cpp`, `pbr.frag`, `debug_line.vert/.frag`), Vulkan `fillModeNonSolid` wireframe support (`RhiTypes.hpp` / `VulkanDevice.cpp`), Editor viewport toolbar controls (`editor/src/main.cpp`), and automated offscreen capture test `[diagnosis][step2]` (`tests/integration/test_golden_render.cpp`):

- **Modes**: `Wireframe`, `ChunkBorders`, `UvVisualization`, `Normals`, `LightValues`, `AoOnly`, `AtlasTileIndex`, `Depth`, `BoundingBoxes`.
- **Release Safety**: `Renderer::m_debugOverlayCapable` defaults to `false` (`Renderer::IsDebugOverlayCapable()`). Only `editor/src/main.cpp` and diagnostic integration tests invoke `SetDebugOverlayCapable(true)`. `Renderer::RenderScene` strips all debug toggles (`debugView`, `debugWireframe`, `debugChunkBorders`, `debugBoundingBoxes`) unless explicitly authorized, verified by `bf_release_guard.png` byte-identity check in CTest.

---

## 2. Symptoms, Diagnostic Evidence, Root Causes & Fixes

### Symptom A — Fine Horizontal/Vertical Scanlines & Dark Stripes Across Surfaces
- **Diagnostic Evidence**: [diag_ao.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_ao.png), [diag_normals.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_normals.png), [bf_before_spawn.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_before_spawn.png), [apex_before.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/apex_before.png)
- **Verified Root Causes**:
  1. Half-resolution SSAO (`ssao.frag`) sampled the full-resolution nearest `D32_FLOAT` depth texture at half-pixel UVs falling on integer texel boundaries, reconstructing finite-difference normals with mismatched texel centers and applying zero blur filter.
  2. `post.frag` applied Contrast-Adaptive Sharpening (`0.26` sharpen kernel) over the unblurred SSAO pattern and texture borders, amplifying single-pixel ringing into dark line bands across surfaces.
  3. CSM shadow sampling (`pbr.frag`) lacked normal-offset bias and hardware slope depth bias (`depthBiasConstant`/`depthBiasSlope`), creating grazing-angle shadow acne stripes.
  4. Procedural textures (`VoxelData.cpp` `WoodLog` `nx=108/144`, `Planks` `ny=104/128`, `AssetImporters.cpp` `MetalPlate` `brush*2.0`) injected synthetic periodic normal ripples.
- **Engine & Shader Fixes**:
  - Updated [ssao.frag](file:///d:/dev/GameEngine/engine/render/shaders/ssao.frag) to reconstruct normals via exact integer `texelFetch` centers (`min-delta` finite differences) and added Pass 4b 5x5 depth-aware bilateral blur ([ssao_blur.frag](file:///d:/dev/GameEngine/engine/render/shaders/ssao_blur.frag)).
  - Replaced noisy CAS oversharpening in [post.frag](file:///d:/dev/GameEngine/engine/render/shaders/post.frag) with clean `SampleCleanFXAA`, brightness (`pc.brightness`), and configurable gamma (`pc.gamma`).
  - Added normal-offset shadow lookup + early back-face skip (`dot(geomN, L) <= 0.001`) in [pbr.frag](file:///d:/dev/GameEngine/engine/render/shaders/pbr.frag) and static rasterizer bias (`1.25`, slope `2.0`) on `m_shadowPipeline` ([VulkanDevice.cpp](file:///d:/dev/GameEngine/engine/rhi/src/VulkanDevice.cpp)).
  - Removed periodic normal-map stripes from `MetalPlate`, `WoodLog`, and `Planks`.
- **After Evidence**: [diag_after_ao.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_after_ao.png), [bf_after_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_border.png) — surfaces show smooth contact AO with zero scanline stripes.

---

### Symptom B — Pure Black Side Faces & Crushed Shadows
- **Diagnostic Evidence**: [diag_light.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_light.png), [bf_before_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_before_border.png)
- **Verified Root Causes**:
  1. Procedural IBL ground radiance in [IblGenerator.cpp](file:///d:/dev/GameEngine/engine/render/src/IblGenerator.cpp) was `{0.08, 0.07, 0.06}` multiplied further by `0.45` in `pbr.frag`, causing surfaces where `dot(N, L) <= 0` to crush to `#000000` after ACES tonemapping.
  2. `Renderer::RenderScene` ignored `GpuMaterial::metallic` / `roughness` scalars on `PbrMaterialAsset` when rendering with `MeshRendererComponent` defaults.
- **Engine Fixes**:
  - Raised procedural IBL ground bounce radiance to `{0.24, 0.27, 0.32}` and horizon ground blend to `0.65`.
  - Added minimum sky/ground hemisphere fill (`mix(vec3(0.10,0.11,0.14), vec3(0.18,0.23,0.31), hemi)`) in `pbr.frag` so shaded walls always retain readability while preserving sun/shadow contrast.
  - Properly propagated `GpuMaterial` metallic/roughness multipliers in [Renderer.cpp](file:///d:/dev/GameEngine/engine/render/src/Renderer.cpp).
- **After Evidence**: [bf_after_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_border.png), [sphere_grid.png](file:///d:/dev/GameEngine/docs/evidence/renderer/sphere_grid.png) — shadowed tree trunks and vertical block faces show cool sky bounce detail rather than `#000000`.

---

### Symptom C — Blurry Pixel Art & Edge-Bleed Slivers (`diag_uv.png`, `diag_atlas_tile.png`)
- **Diagnostic Evidence**: [diag_uv.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_uv.png), [diag_atlas_tile.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_atlas_tile.png), [bf_before_spawn.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_before_spawn.png)
- **Verified Root Causes**:
  1. `Renderer::UploadTexture` defaulted to `nearestFilter = false` (`VK_FILTER_LINEAR` magnification), smearing pixel-art texels.
  2. Unpadded `512x256` 2D atlas generated 10 mip levels in `vkCmdBlitImage` across adjacent tile boundaries (`Grass`, `Dirt`, `Torch`), bleeding green/brown slivers onto neighbor borders and forcing `0.05`–`0.95` UV cropping.
- **Engine Fixes**:
  - Added `VK_IMAGE_VIEW_TYPE_2D_ARRAY` (`isArray`, `arrayLayers`) and split `magNearest` (`magFilter = VK_FILTER_NEAREST`, `minFilter = VK_FILTER_LINEAR`, `mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR`, anisotropic filtering up to `16x` clamped to `VkPhysicalDeviceLimits::maxSamplerAnisotropy`) in [RhiTypes.hpp](file:///d:/dev/GameEngine/engine/rhi/include/forge/rhi/RhiTypes.hpp) and [VulkanDevice.cpp](file:///d:/dev/GameEngine/engine/rhi/src/VulkanDevice.cpp).
  - Added `ComputePaddedTileUv` (`>=2px` padding + half-texel inset), `PackPaddedTileAtlas`, and `GenerateMipChain` (CPU sRGB-to-linear box filtering for albedo, tangent-space renormalization for normals) in [AssetImporters.hpp](file:///d:/dev/GameEngine/engine/assets/include/forge/assets/AssetImporters.hpp) / [AssetImporters.cpp](file:///d:/dev/GameEngine/engine/assets/src/AssetImporters.cpp).
  - Added `albedoArray`/`normalArray` (`sampler2DArray` at bindings 13–14) + `pixelArtFilter` support in `Renderer` and `pbr.frag`, and hooked Blockforge's 24 block tiles through the `Texture2DArray` + `pixelArtFilter = true` path.
- **After Evidence**: [bf_after_spawn.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_spawn.png), [bf_after_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_border.png), [diag_after_atlas_tile.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_after_atlas_tile.png).

---

### Symptom D — Depth Precision, FOV/Clipping & Missing Anti-Aliasing
- **Verified Root Causes**: Standard `[0..1]` projection compressed mid/far depth precision; `VulkanDevice` hardcoded `VK_SAMPLE_COUNT_1_BIT` everywhere; default camera FOVs (`55°–65°`) varied across engine/editor.
- **Engine Fixes**:
  - Added `forge::math::PerspectiveReversedZ` (`near -> 1.0`, `far -> 0.0`) in [Math.hpp](file:///d:/dev/GameEngine/engine/core/include/forge/core/Math.hpp) and switched `sky.vert`, `pbr`, `id`, `particle.frag`, `ssao.frag`, `ssao_blur.frag`, `Renderer`, `ViewportCamera`, and all 5 games to **32-bit Reversed-Z** (`near = 0.08f`, default open-world `70°` FOV).
  - Added **4x MSAA** with hardware resolve (`m_msaaHdrTarget` -> `m_hdrTarget`) + `alphaToCoverageEnable` pipeline (`m_pbrCutoutMsaaPipeline`) on desktop, with **FXAA** (`enableFxaa`) fallback on mobile/low-power (`lowPowerMode = true`).

---

## 3. Before / After Evidence Matrix

| Scene | Before | After |
|---|---|---|
| Blockforge Spawn | [bf_before_spawn.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_before_spawn.png) | [bf_after_spawn.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_spawn.png) |
| Blockforge Border View | [bf_before_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_before_border.png) | [bf_after_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_border.png) |
| SSAO Diagnostic | [diag_ao.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_ao.png) | [diag_after_ao.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_after_ao.png) |
| Apex Drop | [apex_before.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/apex_before.png) | [apex_after.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/apex_after.png) |
| Hollowveil | [hollow_before.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/hollow_before.png) | [hollow_after.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/hollow_after.png) |
| Metro Dash | [metro_before.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/metro_before.png) | [metro_after.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/metro_after.png) |
| Peak Climber | [peak_before.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/peak_before.png) | [peak_after.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/peak_after.png) |

---

## 4. Remaining Game-Level / Control Issues Tracked for Items 2–7

1. **Controls, Camera & Input Feel (Item 2 — Step 3)**: Raw mouse capture, rebindable keybinds, gamepad response curves, multi-touch virtual sticks/swipes, coyote time/jump buffering/step-up, camera wall collision, and in-game settings menu still need to be built in the engine.
2. **Blockforge World & Meshing (Item 3 — Step 4)**:
   - Digging at chunk boundary `(15, y, 6)` exposes missing adjacent chunk faces until full neighbor chunk lookup + border neighbor rebuilds are implemented (visible in [bf_after_border.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_border.png)).
   - Spawn placement does not yet enforce a multi-block horizontal clearance check (snow block adjacent to right edge in [bf_after_spawn.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/bf_after_spawn.png)).
   - Naive per-block quad emission shown in [diag_wireframe.png](file:///d:/dev/GameEngine/docs/evidence/diagnosis/diag_wireframe.png) awaits greedy meshing, integer vertex positions, smooth voxel lighting floodfill, and proper AO quad flip.
3. **Apex Drop, Metro Dash, Hollowveil, Peak Climber Visual & Gameplay Upgrades (Items 4–7)**: Stylized higher-detail procedural/authored models, HUD/gameplay depth, feel tuning, and polish remain scheduled sequentially after Items 2 & 3.
