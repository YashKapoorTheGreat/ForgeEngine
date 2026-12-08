# Game 2 Design Document: *Metro Dash*

- **Genre**: 3D 3-Lane Endless Runner (*Subway Surfers* style, 100% original code & procedural/CC0 assets)
- **Target Executable**: `games/metro_dash/forge_metro_dash` (Zero ImGui / Editor dependencies)
- **Rendering**: Forge 3D HDR PBR + IBL + 3-Cascade CSM Shadows + Dynamic Track Signal Point Lights + Soft Jetpack/Hoverboard/Coin-Sparkle Particles + Edge-Directed Sharp FXAA/CAS + Single-Pass sRGB Output + Native `SpriteBatch2D` & `Roboto-Medium` TTF HUD/Menus.
- **Performance Target**: **<= 16.67 ms (60+ FPS)** frame budget on both desktop & mobile quality profile.

---

## 1. Core Mechanics (Vertical Slice & Full Release)

1. **Three-Lane Sprinting**:
   - Lanes `{-1, 0, +1}` mapped smoothly to world X `{-2.8m, 0.0m, +2.8m}` along `-Z` forward rail tracks.
   - Speed scales smoothly from `16.0 m/s` up to `36.0 m/s` as distance climbs.
   - Smooth critically-damped lateral interpolation + runner bank tilt when switching lanes.
2. **Jump, Roof-Running & Roll / Fast-Fall**:
   - Crisp arc jump (`v_y = 11.2 m/s`, gravity `-30 m/s^2`) clears low barriers and mounts ramps.
   - **Train Ramps**: Running onto yellow trackside ramps lifts `groundHeight` smoothly up to boxcar roof height (`y = 3.25m`), enabling continuous multi-car rooftop chains!
   - **Roll / Slide (`S` / `Down` / Swipe Down)**: Shrinks capsule hitbox height to `0.75m` for `0.65s` to duck under overhead signal portals; pressing Roll mid-air triggers a snappy Fast-Fall slam (`v_y = -24 m/s`)!
3. **Obstruction & Near-Miss Guard Chase**:
   - Head-on collision into a barrier or train front ends the run (unless shielded by an active **Hoverboard**, which shatters to knock the hazard aside and grants `1.5s` grace!).
   - Side-scraping an obstacle during a late lane switch triggers a non-fatal **Stumble** & brings the chasing track guard close behind for `5s`; stumbling again while the guard is close ends the run.
4. **Power-Ups & Collectibles**:
   - **Coins**: Spawned in lane ribbons, jump arcs, ramps, boxcar roofs, and high-altitude sky trails.
   - **Coin Magnet**: Attracts nearby coins smoothly across all 3 lanes into the runner.
   - **Twin Jetpack**: Launches player to `y = 6.8m` aerial lane above obstacles with twin orange/cyan flame trails and elevated gold coin arcs.
   - **Spring Sneakers**: Boosts jump impulse cleanly (`1.45x` height) for vaulting onto boxcar roofs from track level.
   - **2X Multiplier**: Doubles live run score progression.
   - **Hoverboard (`E` / `Shift` / HUD button)**: Consumes 1 stored board charge for a `25s` crash shield + glowing neon hover trail.

---

## 2. Controls (Desktop Keyboard, Mouse Swipe & Touch)

| Action | Keyboard | Mouse / Touch |
|---|---|---|
| Move Left | `A` / `Left Arrow` | Drag / Swipe Left (`SwipeDirection::Left`) |
| Move Right | `D` / `Right Arrow` | Drag / Swipe Right (`SwipeDirection::Right`) |
| Jump | `W` / `Up Arrow` / `Space` | Drag / Swipe Up (`SwipeDirection::Up`) |
| Roll / Fast-Fall | `S` / `Down Arrow` | Drag / Swipe Down (`SwipeDirection::Down`) |
| Activate Hoverboard | `E` / `B` / `Shift` | Click / Tap `BOARD` HUD pill |
| Pause | `Esc` / `P` | Click `PAUSE` button |

---

## 3. Roster, Upgrades, Audio & Save Schema

- **4 Unlockable Runners**:
  1. **Alex (Track Hood)** — Starter (Crimson jacket, cyan cap)
  2. **Nova (Neon Dash)** — 600 coins (Electric teal + yellow visor)
  3. **Volt (Cyber Courier)** — 1,400 coins (Cobalt + orange armor)
  4. **Auric (Grand Sprinter)** — 2,600 coins (Gold + obsidian trim)
- **Shop & Upgrades**:
  - 4 Upgradable Power-Up Durations (`Levels 1..5`): **Magnet**, **Jetpack**, **Sneakers**, **2X Multiplier** (`200 * level^2` coins).
  - Buy consumable **Hoverboards** (`50 coins` each).
- **Audio (`AudioEngine`)**:
  - Synthwave arcade track loop (`Music` bus) + distinct procedural WAVs (`SFX` & `UI` buses): coin streak ping, lane dash swoosh, jump/sneaker bounce, slide scrape, power-up chord, jetpack thruster pulse, board shield shatter, guard whistle / crash thud, button click, upgrade fanfare.
- **Save Schema (`SaveSystem` JSON v1, `metro_dash.json`)**:
  - `coins`, `highScore`, `bestDistance`, `hoverboards`, `selectedCharacter`, `unlockedCharacters[4]`, `powerupLevels[4]`, `settings` (`masterVolume`, `musicVolume`, `sfxVolume`, `lowPowerMode`).

---

## 4. Automation, Tests & Evidence Plan

- **Unit Tests (`forge_unit_tests`)**:
  - Lane clamping & transition timing, jump & fast-fall physics, ramp-to-roof height transition, overhead gantry clearance check (rolling clears vs upright collides), Magnet coin attraction, Jetpack obstacle bypass, Hoverboard shield crash absorption, Multiplier scoring, and `SaveSystem` persistence round-trip.
- **Integration Golden Render (`forge_integration_tests`)**:
  - Renders 3-lane metro tracks, PBR boxcar trains, ramp, animated runner, coins, power-up particles, and native TTF HUD offscreen cleanly (`golden_dash.png`).
- **Evidence & Profiling (`docs/evidence/games/metro_dash/`)**:
  - CLI flags `--script-run`, `--frames N`, `--screenshot path`, `--menu-screenshot path`, `--shop-screenshot path`, `--seq-dir dir`, `--profile-out csv`, `--save-dir dir`.
  - Capture Menu, Shop, Active Track Running, Jetpack Aerial View, Animated GIF (`running.gif`), and 300-frame `PROFILE.md` (< `16.67 ms`).

---

## 5. Control & Feel Parameters (`RunnerCamera` + `VirtualTouchController` Lock)
- **Lane & Swipe Feel**:
  - `TouchControlsConfig`: `swipeThresholdNorm = 0.038`, `swipeBufferWindowSec = 0.16`, immediate re-arm cooldown `0.055 s` so back-to-back diagonal swipe combos (lane switch → jump / fast-fall) queue cleanly without thumb lift.
  - `InputBuffer`: Jump buffer `0.14 s`, Roll/Fast-Fall buffer `0.14 s`, Lane swap queue `0.15 s` allowing queued lane switch to fire immediately on switch completion.
  - Lateral transition duration `0.115 s` (`kLaneSwitchSpeed = 24.0 m/s^2` critically damped), peak roll/bank tilt `±16°`.
- **Runner Camera (`RunnerCameraConfig`)**:
  - `baseFovDeg = 58°`, `boostFovDeg = +8°` at max run speed, `laneFollowSpeed = 14.0/s`, `heightFollowSpeed = 10.0/s`, `camDistance = 6.2 m`, `camHeightOffset = 3.2 m`, `lookAheadDist = 14.0 m`, Reversed-Z `near = 0.08 m`.
- **Settings Integration**: Sensitivity, FOV (`55°–85°`), Brightness, Graphics Quality (`Low / Medium / High`), Keybinds, and Audio buses via shared `GameSettings`.
