# *Peak Climber* — Frame-Time Performance Profile

- **Build**: `windows-msvc` (`/O2 /Ob1 /DNDEBUG`)
- **Resolution**: `1280x720`, `120 Hz` Box2D physics + sub-frame pose interpolation + synchronized X camera tracking, 2.5D HDR PBR + IBL + 3-Cascade CSM Shadows + Forward+ Headlight + SSAO + Bloom + Edge-Directed FXAA/CAS + Single-Pass sRGB + Native TTF HUD
- **Workload**: 240 scripted continuous driving frames on Stage 0 (*Emerald Hills*, `Trail Buggy`), streaming `512x512` terrain chunks, pickups, exhaust/dirt particles, and live dials.

| Metric | Value | Budget (`16.67 ms`) |
|---|---|---|
| Samples Captured | 240 frames | — |
| Average GPU/Render Frame Time | **6.71 ms** (~149 FPS) | **PASS** (40% of 60 FPS budget) |
| P95 Frame Time | **9.77 ms** | **PASS** |
| Max Frame Time | **17.63 ms** | Initial chunk/material upload spike |
| Average Draw Calls / Frame | **239.6** | Low batch overhead |
| Average Triangles / Frame | **33,344** | Mobile & desktop friendly |

Raw CSV data: [profile_hills.csv](file:///d:/dev/GameEngine/docs/evidence/games/peak_climber/profile_hills.csv)
