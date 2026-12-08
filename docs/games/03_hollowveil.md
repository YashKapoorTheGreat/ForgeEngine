# Game 3: *Hollowveil* — Design & Architecture Lock

## 1. Concept & Target Experience
- **Genre**: 2D atmospheric Metroidvania action-platformer in the style of *Hollow Knight*.
- **Target Budgets**: 60 FPS (`<= 16.67 ms` per frame) on `1280x720` desktop and `arm64-v8a` Android Vulkan devices.
- **Standalone Isolation**: Zero Dear ImGui / editor dependencies; UI drawn cleanly with `SpriteBatch2D` and `assets/fonts/Roboto-Medium.ttf`.

## 2. Core Gameplay Loop
1. **Tight Responsive Platforming**:
   - Crisp horizontal acceleration/deceleration (`9.5 m/s` run speed), variable-height jump (`W`/`Space`), 110 ms coyote time, 120 ms jump buffer.
   - **Shadow Dash** (`LShift`/`L`): brief invulnerable horizontal burst with cool afterimage particles (cooldown 0.65 s, refreshes on ground or pogo).
   - **Wall-Grip & Wall-Jump** (unlocked cleanly in *Fungal Grotto* via *Mantis Claw* relic): slide down vertical cavern walls and kick diagonally upward.
   - **Monarch Double-Jump** (unlocked in *Luminous Cistern* via *Monarch Wings* relic): extra mid-air jump + downward feather burst.
2. **Combat, Pogo-Slashing & Soul Focus**:
   - **4-Way Blade Slash** (`J` / Left-Click): forward, up, or downward arcs; hitting enemies or cave spikes from above triggers a **Pogo Bounce** refreshing air mobility.
   - **Hit-Stop & Camera Shake**: 45 ms hit-stop impulse + directional knockback + spark bursts on impact.
   - **Soul Meter & Focus Heal** (`H`): landing blade hits charges Soul (`0..100`); casting Focus consumes `33` Soul to restore `+1 Mask` HP (up to max 5 masks).
3. **Interconnected Zones, Benches & Boss**:
   - Unified multi-zone tilemap (`144 x 42` tiles via `forge::gameplay::TilemapData`):
     - **Ashen Crossroads**: starting ruin, Bench #1, Crawlers, relic signposts.
     - **Fungal Grotto**: vertical shaft climb, spike pogo bridge, Winged Buzzers, *Mantis Claw* relic pedestal.
     - **Luminous Cistern**: lantern bridges, armored Sentinels, *Monarch Wings* pedestal, Bench #2.
     - **Sanctum Vault**: locked arena fight against the multi-phase **Warden of Hollowveil** (telegraphed Charge, Overhead Slam Shockwaves, Void Projectiles, Enrage Phase 2) culminating in Victory Crest.
4. **Charms, Economy & Persistence**:
   - Defeating enemies drops **Pale Shards** currency.
   - 4 equippable Charms (`Longblade`, `Quickstrike`, `Soul Reservoir`, `Vanguard Shell`), persistent via `forge::gameplay::SaveSystem` (`hollowveil.json`), equipped via Benches or the Charm Altar menu.

## 3. Controls (Desktop & Android Touch)
- **Desktop**: `A/D` or `Left/Right` Move · `W/Space/K` Jump · `S` Look/Down-Aim · `J`/LMB Slash (`W+J` Up, `S+J` Pogo) · `LShift`/`L` Dash · `H`/`U` Focus Heal · `E` Rest at Bench / Interact · `C` Charms · `P`/`Esc` Pause.
- **Android**: Scaled logical `720p` touch overlay — bottom-left `LEFT`/`RIGHT` thumb pads; bottom-right `JUMP`, `SLASH`, `DASH`, `HEAL` action buttons; contextual `BENCH` interact badge.

## 4. Engine Subsystems Exercised
- `forge_render`: 2.5D depth-layered tile meshes, glowing PBR lantern crystal points, atmospheric subterranean fog, bloom, ACES tonemapping, native TTF HUD + minimap.
- `forge_gameplay`: `TilemapData`, `ParticleSystem`, `SaveSystem`.
- `forge_audio`: Atmospheric minor-key synth cave BGM + 9 synthesized combat/platformer WAV SFX.
- `forge_core` & `forge_platform`: SDL3 input/touch/window + `FileSystem::GetUserDataDir` Android internal saves.

## 5. Control & Feel Parameters (`CharacterMotor` + `InputBuffer` Lock)
- **Platforming Tuning**:
  - Ground `walkSpeed = 9.5 m/s`, crisp snap `groundAccel = 78.0 m/s²`, `groundDecel = 86.0 m/s²`, `airControl = 0.78`, `airAccel = 48.0 m/s²`.
  - Jump impulse `v_y = 13.8 m/s`, gravity `34.0 m/s²`, variable jump release cut (`1.85x` gravity when Jump released early).
  - Forgiveness & Responsiveness (`InputBuffer` + `CharacterMotor`): `coyoteTimeSec = 0.11 s`, `jumpBufferSec = 0.13 s`, Slash/Dash buffer `0.11 s`, pogo bounce `v_y = 12.6 m/s`, `hitStopSec = 0.045 s`.
- **Gamepad & Multi-Touch**: `DeadZoneConfig` `innerRadial = 0.16`, `responseExponent = 1.45` (crisp platformer direction snaps without analog drift); multi-touch left virtual pad + dedicated `JUMP`/`SLASH`/`DASH`/`HEAL` buttons.
- **Fixed Timestep & Settings**: `1/60 s` deterministic physics loop with interpolated knight/enemy sprite transforms; FOV (`46°` baseline), Brightness, Graphics Quality, Keybinds, and Volumes via `GameSettings`.
