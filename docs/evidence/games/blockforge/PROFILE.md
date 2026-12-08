# Blockforge — Frame Timing & Binary Profile

- **Build Configuration**: Windows MSVC (`Release` / `windows-msvc`), Vulkan RHI (`1280x720`), scripted gameplay (`--script-play`, no per-frame PNG disk dumps)
- **Baseline 180-Frame Run**:

| Metric | Measured Value | Budget / Requirement | Status |
|---|---|---|---|
| Average Render Time | `9.06 ms` | `<= 16.67 ms` (60 FPS) | PASS |
| P95 Render Time | `9.98 ms` | `<= 16.67 ms` | PASS |
| Max Frame Render Time (initial 49-chunk GPU upload burst) | `33.01 ms` | `<= 16.67 ms` steady | NOTE (steady P95 `9.98 ms`) |
| Average Draw Calls / Frame | `309` | `< 500` | PASS |
| Average Triangles / Frame | `525,606` | — | PASS |
| Editor / ImGui DLL Dependencies (`dumpbin`) | None (`SDL3.dll`, `fmt.dll`, `spdlog.dll`, CRT/Win32 only) | Zero ImGui/Editor deps | PASS |

- **Current Commit Steady-State Re-Verification (2026-12-08, `90` frames, `forge_blockforge.exe --frames 90 --profile-out`)**:
  - **All 90 frames**: Average **114.2 FPS**
  - **Steady-state (frames 1–89, after initial warmup)**: Average **113.8 FPS**, Average `update_ms` **`0.037 ms`**, Average `render_ms` **`9.01 ms`**, P95 `render_ms` **`9.93 ms`**, `351` draw calls, `403,539` triangles, Peak Working Set **`420.5 MB`** (sampled in 120-frame run; steady 118-frame avg `95.1 FPS` / `10.87 ms` `render_ms`).
  - **Showcase capture run with offscreen PNG dumps** ([profile_live.csv](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/profile_live.csv)): frames 75–119 recorded `44.9–50.5 FPS` (`16.6–25.4 ms` `render_ms`) under synchronous PNG capture stalls.

## Evidence Files
- [menu.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/menu.png)
- [crafting.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/crafting.png)
- [gameplay.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/gameplay.png)
- [gameplay.gif](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/gameplay.gif)
- [golden_blockforge.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/golden_blockforge.png)
