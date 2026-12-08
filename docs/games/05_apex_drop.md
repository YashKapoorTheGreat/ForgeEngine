# Game 5: *Apex Drop* — Design & Architecture Lock

## 1. Concept & Target Experience
- **Genre**: Third-person 3D tropical island battle-royale shooter in the style of *Free Fire*.
- **Target Budgets**: 60 FPS (`<= 16.67 ms` per frame) on `1280x720` desktop and `arm64-v8a` Android Vulkan.
- **Standalone Isolation**: Zero ImGui/editor dependencies; native `SpriteBatch2D` + `Roboto-Medium.ttf` minimap, health/shield bars, killfeed, zone timer, and virtual touch controls.

## 2. Core Gameplay Loop
1. **Airborne Glider Drop & 3D Tropical Island**:
   - `180 x 180 m` procedural tropical island heightfield with coastal beaches, rocky ridge, palm groves, **Watchtowers**, **Warehouse Compound**, and **Shipping Crates** forming tactical cover.
   - Run begins high in the sky descending by parachute/glider (`Space` / `[DROP]` flare steer toward any compound landing zone) before touching down cleanly on terrain.
2. **Weapons, Armor, Medkits & Ground Loot**:
   - 4 weapon classes with distinct damage, fire-rate, spread, magazine capacity, and projectile tracer speeds: **Tactical Pistol**, **Rapid SMG**, **Assault Rifle**, and **Breach Shotgun**.
   - Ground pickups glow with color beacons: Weapons, Ammo Crates, **Tactical Vest (+50 Shield)**, and **Medkit (+40 HP)**.
3. **Shrinking Storm Zone & Tactical AI Bots**:
   - Up to 16 total combatants (Player + 15 AI Bots navigated across the island via `GridPathfinder` 2D grid overlaid onto height/obstacle blocks).
   - Bots loot nearby weapons, seek positions inside the shrinking safe zone circle, take cover behind crates/structures, and engage line-of-sight targets with tracer fire.
   - Multi-stage shrinking electric-blue **Safe Zone** ring (`Renderable translucent dome walls`) dealing ticking storm damage outside its radius.
4. **LAN UDP Networking (`forge_net`) & Persistence**:
   - Non-blocking cross-platform UDP socket host/client (`Winsock2` / POSIX) running 20 Hz world snapshots + 100 ms snapshot interpolation buffer (`NetSession`), tested both in localhost socket unit tests and LAN Lobby toggles (`SOLO vs BOTS`, `HOST LAN :27015`, `JOIN LAN`), plus career stats persistence via `SaveSystem` (`apex_drop.json`).

## 3. Controls (Desktop & Android Touch)
- **Desktop**: `WASD` Move · `Mouse Drag / Q-E / Arrows` Aim Camera · `LMB` / `F` Fire · `R` Reload · `Shift` Sprint · `Space` Jump / Open Glider · `1-3` Weapon Slots · `H` Medkit · `P`/`Esc` Pause.
- **Android**: Left touch pad (`FWD`/`BACK`/`L`/`R`), Right screen touch-drag aim, dedicated `FIRE`, `JUMP`, `RELOAD`, `MEDKIT`, `LOOT` buttons, plus minimap & safe-zone timer.

## 4. Control & Feel Parameters (`ThirdPersonCamera` + `Physics3D` / `CharacterMotor` Lock)
- **Third-Person Camera (`ThirdPersonCameraConfig`)**:
  - `baseFovDeg = 70°`, ADS `aimFovDeg = 50°`, `armLength = 4.6 m`, `aimArmLength = 2.4 m`, `shoulderOffsetRight = ±0.58 m` (smooth `ToggleShoulderSwap()` on `Q`/`V`), `followSmoothing = 16.0/s`, `aimBlendSpeed = 12.0/s`.
  - Ray-probed camera collision (`collisionSkin = 0.24 m`) pulls camera cleanly forward inside watchtowers/compounds without wall clipping and relaxes back smoothly.
- **Raw Mouse & Gamepad Aiming**:
  - Relative mouse lock (`SetRelativeMouseMode(true)`) during active match with unaccelerated raw deltas (`0.0024 * mouseSensitivity`, scaled `0.55x` while aiming down sights).
  - Gamepad `DeadZoneConfig`: `innerRadial = 0.15`, `outerThreshold = 0.95`, `responseExponent = 1.75` for fine tracking + fast snap turns.
- **Character Controller & Physics (`CharacterController3DComponent`)**:
  - `walkSpeed = 6.2 m/s`, `sprintSpeed = 8.4 m/s`, `acceleration = 44.0 m/s²`, `deceleration = 36.0 m/s²`, `airControl = 0.42`, `coyoteTimeSec = 0.11 s`, `jumpBufferSec = 0.14 s`, `maxSlopeDeg = 46°`, fixed `1/60 s` physics step with interpolated render transforms.
