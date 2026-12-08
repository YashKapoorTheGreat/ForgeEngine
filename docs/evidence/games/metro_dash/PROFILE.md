# *Metro Dash* — Frame-Time Performance Profile

- **Build**: `windows-msvc` (`/O2 /Ob1 /DNDEBUG`)
- **Resolution**: `1280x720`, 3D HDR PBR + IBL + 3-Cascade CSM Shadows + Point Lights + SSAO + Bloom + Edge-Directed FXAA/CAS + Single-Pass sRGB + 14-Bone GPU Skeletal Skinning + Particles + Native TTF HUD
- **Workload**: 238 measured scripted gameplay frames (frames 2–239 of a 240-frame run) sprinting across 3-lane track chunks with flanking city skyline towers, static/express trains, train ramps, low/high barriers, coins, hovering shield, and active chaser guard.

| Metric | Value | Budget (`16.67 ms`) |
|---|---|---|
| Samples Captured | 238 frames (after initial warmup) | — |
| Average GPU/Render Frame Time | **6.68 ms** (~150 FPS) | **PASS** (40% of 60 FPS budget) |
| P95 Frame Time | **7.96 ms** | **PASS** |
| Max Frame Time | **10.62 ms** | **PASS** |
| Average Draw Calls / Frame | **410.0** | Clean chunk culling |
| Average Triangles / Frame | **59,682** | Desktop & mobile friendly |

Raw CSV data: [profile_dash.csv](file:///d:/dev/GameEngine/docs/evidence/games/metro_dash/profile_dash.csv)
