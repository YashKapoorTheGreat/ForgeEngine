# Game 1 Design Document: *Peak Climber*

- **Genre**: 2D Physics Hill-Climbing Driving Game (*Hill Climb Racing* style, 100% original code & procedural/CC0 assets)
- **Target Executable**: `games/peak_climber/forge_peak_climber` (Zero ImGui / Editor dependencies)
- **Rendering Presentation**: 2.5D HDR PBR + CSM Sun Shadows + Atmospheric Sky + Soft Particles (side-scrolling perspective camera along `-Z`) paired with native `SpriteBatch2D` + `Roboto-Medium` TTF HUD/Menus.
- **Physics Simulation**: Genuine Box2D v3 rigid bodies on `XY` plane (`b2CreateChain` smooth terrain segments with ghost points + `b2CreateWheelJoint` spring/damper/motor suspension + driver neck rollover sensor/contact check).

---

## 1. Core Gameplay Loop (Vertical Slice & Full Game)

1. **Drive & Balance**: Hold **Gas** (`D` / `Right` / `W` / on-screen Pedal) to accelerate wheels and pitch nose UP in mid-air; hold **Brake / Reverse** (`A` / `Left` / `S` / on-screen Pedal) to brake/reverse wheels and pitch nose DOWN in mid-air.
2. **Momentum & Fuel Tension**: Driving drains the fuel tank continuously; high RPM & boost drain slightly faster. Collecting red **Fuel Canisters** placed along terrain crests/valleys restores fuel to 100%. Running dry ends the run cleanly once momentum stops ("OUT OF FUEL!").
3. **Rollover Crash**: Tilting upside-down so the driver's helmet/rollcage contacts the terrain (`neckContact`) triggers an impact sound + dust/sparks burst and ends the run ("NECK FLIP!").
4. **Tricks & Coin Economy**:
   - **Airtime Bonus**: Sustained wheels-off-ground flight awards coins + HUD popup (`AIRTIME! +...`).
   - **Wheelie Bonus**: Sustained front-wheel-off-ground acceleration awards bonus coins.
   - **Flip / Backflip Bonus**: Full ±360° chassis rotation in mid-air awards `+500` coins + sparkle burst + chord chime.
   - **Stage Distance Milestones**: Passing `100m`, `250m`, `500m`, `800m`, `1200m`... awards milestone bonuses and renders physical checkered PBR distance flags in the world.

---

## 2. Content Roster (Full Release Feature Lock)

### A. Four Vehicles (Unlockable & Upgradable in Garage)
| ID | Name | Mass & Chassis | Suspension | Drive | Signature Feel |
|---|---|---|---|---|---|
| 0 | **Trail Buggy** *(Starter)* | Light open roll-cage (balanced) | 4.8 Hz / 0.55 damping | RWD + balanced mid-air pitch | Agile jumper, responsive flips |
| 1 | **Dune Quad** | Ultra-light narrow wheelbase | 5.5 Hz / 0.45 damping | AWD sporty torque | High acceleration & trick flip machine |
| 2 | **Rally Coupe** | Wide aero body, low CG | 5.2 Hz / 0.70 damping | High top speed | Fast flat-out climber, stable landings |
| 3 | **Lunar Rover** | Heavy wide chassis, big knobby tires | 4.2 Hz / 0.65 damping | High-torque 4WD + extra fuel capacity | Monster hill grip & boulder/ridge traversal |

### B. Four Upgrades per Vehicle (Levels 1 → 5)
1. **Engine**: Increases drive torque multiplier and top wheel angular speed (`+12%` per level).
2. **Suspension**: Increases spring frequency & damping stability (`+10%` stability & travel tuning).
3. **Tires**: Increases surface friction (`+0.12` per level) and rolling grip on steep hills.
4. **Fuel Tank**: Increases max fuel capacity (`+15%` per level, reducing consumption pressure).

### C. Four Stages (Unlockable with Coins)
| ID | Stage Name | Gravity | Terrain Friction | Terrain Character & Visuals |
|---|---|---|---|---|
| 0 | **Emerald Hills** *(Starter)* | `-9.81 m/s²` | `1.00` | Smooth rolling green meadow ridges, wooden bridges/ramps, sunny clear sky |
| 1 | **Redrock Canyon** | `-9.81 m/s²` | `0.88` | Steep sandstone mesas, sharp drops, dusty orange haze & desert boulders |
| 2 | **Frostbite Pass** | `-9.81 m/s²` | `0.58` | Icy slippery alpine peaks, high jumps, glossy snow sheen |
| 3 | **Crater Zero (Moon)** | `-2.60 m/s²` | `0.90` | Low-gravity craters & towering launch ramps for mega flips, basalt cliffs & twilight sky |

---

## 3. UI Flows, Controls, Audio & Save Schema

### UI Screens (Native `SpriteBatch2D` + `Roboto-Medium` TTF, zero ImGui)
- **Title / Main Menu**: *Play Now*, *Garage & Vehicles*, *Stages*, *Settings*, *Reset Save*, *Quit*, plus live animated preview vehicle idling on gentle hills in the background.
- **Garage Screen**: Vehicle switcher (unlocked / buy with coins), 4 upgrade bars + level indicators + buy button, stats summary (Torque / Grip / Suspension / Tank).
- **Stage Select Screen**: 4 stage cards showing gravity, best distance record, unlock cost, and *Drive Stage* CTA.
- **Settings Screen**: Master Volume, Music Volume, SFX Volume sliders (interactive click/drag), Low-Quality / Mobile Budget mode toggle (`enableSsao` / `enableBloom`), Back.
- **In-Game HUD**:
  - Top-left: **Fuel Bar** (flashes red below 25%), **Coins** counter, **Distance / Best Distance** bar.
  - Top-right: **FPS / Frame Time** toggleable pill, **Pause (`Esc` / `P`)** button.
  - Center-top: Floating animated **Trick / Milestone Popups**.
  - Bottom-left & Bottom-right: **Brake** (`A`/`Left`/`S`) and **Gas** (`D`/`Right`/`W`) visual pedals (interactive with mouse/touch OR keyboard!) + center-bottom live **RPM & Speedometer** arc needles.
- **Pause Overlay**: *Resume*, *Restart Stage*, *Settings*, *Return to Menu*.
- **Run Summary Overlay**: Cause of stop (*OUT OF FUEL* / *NECK FLIP*), Distance reached (`New Record!` highlight), Breakdown (*Collected Coins + Trick Bonus + Milestone Bonus*), *Retry* / *Garage* / *Menu*.

### Controls
- **Gas / Nose Up**: `D`, `Right Arrow`, `W`, or click/touch right **GAS** pedal.
- **Brake / Reverse / Nose Down**: `A`, `Left Arrow`, `S`, or click/touch left **BRAKE** pedal.
- **Restart Run**: `R` (quick restart).
- **Pause / Back**: `Esc` or `P`.
- **Headless Automated Demo & Capture**: CLI flags `--script-drive`, `--frames <N>`, `--screenshot <path>`, `--stage <0-3>`, `--vehicle <0-3>`, `--profile-out <path>`.

### Audio (`forge::audio::AudioEngine`, Synthesized Procedural WAVs + Spatial/Bus Mixing)
- Dedicated `Music`, `SFX`, and `UI` mixer buses controlled by Settings.
- Continuous RPM-responsive procedural engine pulse / chug SFX modulated by throttle & angular velocity.
- Distinct synthesized WAV clips for: Coin pickup, Fuel refill glug/chime, Air trick chord, Jump landing thud, Crash impact, Button click, Upgrade/Unlock fanfare, plus stage-appropriate synth loop BGM.

### Save System (`forge::gameplay::SaveSystem` JSON v1)
- Saved at user save path (`saves/peak_climber.json`, or configurable path for tests):
  - `coins`, `selectedVehicle`, `selectedStage`
  - `unlockedVehicles[4]`, `unlockedStages[4]`
  - `upgrades[4][4]` (`engine`, `suspension`, `tires`, `fuel` levels 1..5 per vehicle)
  - `bestDistances[4]` (per stage in meters)
  - `settings`: `masterVolume`, `musicVolume`, `sfxVolume`, `lowPowerMode`

---

## 4. Architecture & Engine Extensions Required

To keep game code clean and make these capabilities reusable across Games 2–5:
1. **`forge_physics` (`Physics2D`)**:
   - Extend `PhysicsWorld2D` cleanly with:
     - `CreateTerrainChain(points, friction, restitution)` -> returns opaque chain/body handle; smooth `b2CreateChain` collision with ghost endpoints.
     - `CreateWheelJoint(...)` / `SetWheelJointMotor(...)` / `DestroyBody(...)` / `DestroyJoint(...)` / `DestroyChain(...)` / `ApplyTorque(...)` / `GetAngle(...)` / `GetAngularVelocity(...)` / `HasBodyContact(...)`.
2. **`forge_render` (`SpriteBatch2D` + `Renderer`)**:
   - Support per-texture runs in `SpriteBatch2D` (`DrawText`, `DrawQuadRotated`, `DrawCircle`, `DrawRing`, `DrawLine`) so any runtime game can render crisp TTF menus, HUDs, dials, and icons without ImGui.
   - Add `Renderer::UploadFontTexture(const assets::FontAtlasData&)` and fix `overlay2D` `srgbToLinear` output flag to match swapchain/offscreen color target format.
   - Add procedural multi-material registration helpers or let games upload custom `MeshData` chunks (`procedural` chunk names with smooth terrain cross-section vertices) and `PbrMaterialAsset` via existing `Renderer::UploadMesh` / `UploadMaterial`.
3. **Shared Runtime Font Asset**:
   - Place `Roboto-Medium.ttf` under `assets/fonts/Roboto-Medium.ttf` (Apache-2.0) so runtime games never touch `editor/` assets.

---

## 5. Verification, Tests & Performance Budget

- **Performance Budget**: Frame time `<= 16.67 ms` (60+ FPS desktop & target mobile quality profile) measured via `--profile-out` CSV across a 300-frame active driving run and committed under `docs/evidence/games/peak_climber/`.
- **Automated Tests**:
  - Box2D 2D wheel-joint vehicle test in `forge_unit_tests`: verifies vehicle spawns settled on `CreateTerrainChain`, accelerates forward (`x` increases), compresses suspension under gravity, and `DestroyChain`/`DestroyBody` cleans up without leaks.
  - Peak Climber simulation/economy test: deterministic physics step, coin/fuel pickup & consumption, flip trick accumulator, upgrade stat scaling, and `SaveSystem` persistence round-trip.
  - Integration golden-frame test in `forge_integration_tests` (or Peak Climber `--script-drive` verification): drives the vehicle over rolling PBR terrain, collects coins, emits exhaust particles, renders live HUD, and commits screenshots + animated driving GIF under `docs/evidence/games/peak_climber/`.

---

## 6. Control & Feel Parameters (`forge_gameplay` Layer Lock)
- **Input Mapping**: Primary Throttle (`D`/`Right`/`W`/RT/Gamepad East/South), Brake & Reverse (`A`/`Left`/`S`/LT/Gamepad West), Quick Restart (`R`), Pause (`Esc`/`P`), multi-touch pedals with `UiInputContext`.
- **Gamepad Curve**: Trigger analog ramp `innerDeadZone = 0.10`, `responseExponent = 1.35`; left stick fallback pitch torque deadzone `0.15`.
- **Simulation Timing & Camera**: Fixed physics step `1/60 s` (`FixedTimestepLoop`, max 5 substeps) with interpolated chassis/wheel render transforms; 2.5D follow camera `FOV = 41°` (Reversed-Z `near = 0.08 m`), speed look-ahead `0.42 * vx`, height damping `4.5/s`, distance zoom band `15.5–21.0 m`.
- **In-Game Settings Integration**: Exposes `GameSettings` sliders for Brightness, Master/SFX/Music volume, Graphics Quality (`Low / Medium / High`), and Rebindable Pedal Keys.
