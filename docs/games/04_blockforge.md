# Game 4: *Blockforge* — Design & Architecture Lock

## 1. Concept & Target Experience
- **Genre**: First-person infinite 3D voxel sandbox in the style of *Minecraft*.
- **Target Budgets**: 60 FPS (`<= 16.67 ms` per frame) target at `1280x720` desktop (live showcase with 4x MSAA + CSM + SSAO + Bloom + offscreen screenshot dumps recorded `45.5–50.5 FPS` / `16.6–25.4 ms` `render_ms` in [profile_live.csv](file:///d:/dev/GameEngine/docs/evidence/games/blockforge/profile_live.csv)) and `arm64-v8a` Android Vulkan.
- **Standalone Isolation**: Zero ImGui/editor dependencies; native `SpriteBatch2D` / `UiToolkit` + `Roboto-Medium.ttf` HUD (`HP 20/20`, `FOOD 20/20`, mining progress bar, 9-slot hotbar, pickaxe tier + durability badge, world switcher, Minecraft-layout 36-slot `3x9`+`1x9` inventory + `2x2`/`3x3` crafting grids, settings menu).

## 2. Core Architecture & Gameplay Loop
1. **Infinite Chunked World, Biomes & Starter Outpost**:
   - `16 x 48 x 16` chunks with runtime configurable `viewDistance` (`2..5` radius = `5x5..11x11` chunks; Frustum-culled with Reversed-Z `[0..1]`), streamed seamlessly via `forge::core::JobSystem`.
   - Seeded multi-octave 2D height/temperature/moisture noise + 3D cave tunnels yielding **Emerald Plains**, **Sunfire Desert**, **Frostpine Peaks**, and **Quarry Mesa**, with trees, surface water basins, wild flora (`TallGrass`, `Wildflower`), and underground Coal/Iron/Gold/Diamond ores.
   - Surface spawn (`FindSafeSpawnPos`) scans upward for open air above solid terrain (never inside solid blocks), anchored beside an open stepped starter gazebo outpost (`OakSlab` stairs, timber posts, `Torch`, `Campfire`, `Glowstone`, and an active `CraftingTable`).
2. **Engine-Level Voxel Meshing, Lighting & Materials**:
   - `28` `BlockId` / item types (adding `Stick`, `CraftingTable`, `OakSlab`, `TallGrass`, `Wildflower`, `Glowstone`, `Campfire`) mapped to `28` `16x16` procedural pixel-art tiles in a `Texture2DArray` (`NEAREST` magnification, mipmapped minification, sRGB-correct).
   - Off-thread `3x3` neighbor-aware 6-axis greedy meshing (`present[3][3]`) culls all hidden interior & cross-chunk seam faces with no T-junctions; synchronous seam rebuilds keep block edits crack-free across chunk boundaries.
   - Per-voxel `0..15` sunlight and block-light BFS propagation (`ComputeChunkLighting`) combined with smooth 4-corner vertex Ambient Occlusion (with AO diagonal quad flip) and directional face shading; caves are dark yet readable around warm `Torch`, `Campfire`, and `Glowstone` light sources.
   - Dedicated sorted translucent pass (`BlendMode::AlphaBlend`, `alpha = 0.72f`, `depthWrite = false`) for `Water`, cutout A2C foliage for leaves/flora, and procedural sky dome (`sky.frag`) with day/sunset/night gradient, sun, moon, stars, clouds, and horizon fog.
3. **DDA Voxel Raycast, Breaking/Placing, Mobs & Survival**:
   - Amanatides-Woo 3D DDA traversal (`5.5 m` reach) driving a centered wireframe selection box, hold-to-break progressive timing (`Wood`/`Stone`/`Iron`/`Diamond` Pickaxes with `60`/`132`/`251`/`1561` durability), real spinning/bobbing 3D textured **World Item Drops** on mining/mob kills with gravity/bounce/stack-merge and magnet pickup, `Q` (`DropItem`, rebindable) to eject held items (`Ctrl+Q` full stack), particles, swimming, fall damage, hunger/regeneration, and roaming `MeadowSheep` + nocturnal `CaveSlime` mobs whose `-Z` head/eye orientation matches movement direction (`glm::angleAxis(-mob.yaw, +Y)`).
4. **Minecraft `36`-Slot Inventory, `2x2` & `3x3` Crafting Grids, World Slots & Persistence**:
   - Real per-slot `ItemStack` storage (`kTotalInventorySlots = 36`, max stack `64`): **27 Main Inventory slots (`3x9` grid)** + **9 Hotbar slots (`1x9` bottom bar, `1–9`)**, with empty slots rendered blank.
   - Full Minecraft controls (click-move + LMB hold-drag-drop, RMB half-stack split / place-1, `Shift+LMB` quick-transfer between Hotbar & Inventory or multi-craft Output, click/drop outside modal to toss into 3D world, hover item tooltips), Explorer player portrait/stats card, **Inventory Pocket Grid (`2x2`)** via `E`/`C`, **Crafting Table (`3x3`)** via `RMB`/`K`, and toggleable left **Recipe Book** drawer (`14` recipes).
   - 3-slot persistent world switcher (`slot0`–`slot2` + random seed generator) saving modified chunks, per-slot `ItemStack`s (`slots[36]`), tool durability, time-of-day, and spawn (`blockforge.json`).

## 3. Controls & Keybindings (Desktop & Android Touch)
- **Desktop**: `WASD` Move · Raw Mouse Look (captured in play mode) · `Space` Jump · `LShift` Sprint · `LMB` / `J` Primary (Mine/Attack) · `RMB` / `K` Secondary (Place/Use Crafting Table) · `Q` (`DropItem`) Eject Item (`Ctrl+Q` Stack) · `1-9` Hotbar · `E` / `C` 2x2 Crafting & Drag-Drop Bag · `F` Fly Mode · `F5` Advance Sky Time · `Esc` Pause/Settings.
- **Android Multi-Touch**: Left floating `VirtualTouchController` thumbstick (`leftZoneMaxX = 0.46`) simultaneous with right-half thumb look, plus HUD touch buttons (`MINE`, `PLACE`, `JUMP`, `FLY`, `DROP`, `CRAFT`, `PAUSE`) and tappable Hotbar slots (`blockedNormRects` prevent look-drag interference).

## 4. Control & Feel Parameters (`LookController` + `CharacterMotor` + `FirstPersonCamera` Lock)
- **Cursor Lock & Raw Mouse Look (`LookConfig`)**:
  - Play mode engages `Window::SetRelativeMouseMode(true)` automatically (released in Main Menu, Crafting, Settings, Pause, or focus loss).
  - Unaccelerated raw `xrel`/`yrel` look at `sensitivity = 0.0024 * mouseSensitivity` rad/px (`smoothing = 0.0` raw), pitch clamped `[-1.48, +1.48]` rad, configurable `invertY`.
- **Character Movement (`CharacterMotorConfig`)**:
  - `walkSpeed = 5.4 m/s`, `sprintSpeed = 7.8 m/s`, `groundAccel = 46.0 m/s²`, `groundDecel = 38.0 m/s²`, `airAccel = 16.0 m/s²`, `airControl = 0.48`.
  - `jumpVelocity = 8.6 m/s`, `gravity = 25.0 m/s²`, `coyoteTimeSec = 0.11 s`, `jumpBufferSec = 0.14 s`, `stepHeight = 0.55 m` (smooth automatic step-up over `0.5m` `OakSlab`s), zero wall-sticking axis slide, fixed `1/60 s` physics with interpolated render camera position.
- **First-Person Camera (`FirstPersonCameraConfig`)**:
  - `baseFovDeg = 70°` (adjustable via Settings FOV slider), `sprintFovBoostDeg = +4.5°`, `eyeHeight = 1.62 m`, `nearClip = 0.08 m` Reversed-Z, toggleable `headBobEnabled` (`10.5 Hz`, `ampY = 0.032 m`, `ampX = 0.018 m`).
