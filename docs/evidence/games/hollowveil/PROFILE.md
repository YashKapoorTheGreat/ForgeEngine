# Hollowveil — Frame Timing & Binary Profile

- **Build Configuration**: Windows MSVC (`Release` / `windows-msvc`), Vulkan RHI (`1280x720`), scripted gameplay (`--frames 180 --script-play`)
- **Sample Size**: 180 frames

| Metric | Measured Value | Budget / Requirement | Status |
|---|---|---|---|
| Average Render Time | `6.72 ms` | `<= 16.67 ms` (60 FPS) | PASS |
| P95 Render Time | `7.72 ms` | `<= 16.67 ms` | PASS |
| Max Frame Render Time | `15.51 ms` | `<= 16.67 ms` | PASS |
| Average Draw Calls / Frame | `107` | `< 500` | PASS |
| Average Triangles / Frame | `57,563` | — | PASS |
| Editor / ImGui DLL Dependencies (`dumpbin`) | None (`SDL3.dll`, `fmt.dll`, `spdlog.dll`, CRT/Win32 only) | Zero ImGui/Editor deps | PASS |

## Evidence Files
- [menu.png](file:///D:/dev/GameEngine/docs/evidence/games/hollowveil/menu.png)
- [charms.png](file:///D:/dev/GameEngine/docs/evidence/games/hollowveil/charms.png)
- [gameplay.png](file:///D:/dev/GameEngine/docs/evidence/games/hollowveil/gameplay.png)
- [boss.png](file:///D:/dev/GameEngine/docs/evidence/games/hollowveil/boss.png)
- [gameplay.gif](file:///D:/dev/GameEngine/docs/evidence/games/hollowveil/gameplay.gif)
- [golden_hollowveil.png](file:///D:/dev/GameEngine/docs/evidence/games/hollowveil/golden_hollowveil.png)
