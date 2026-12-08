# Apex Drop — Frame Timing & Binary Profile

- **Build Configuration**: Windows MSVC (`Release` / `windows-msvc`), Vulkan RHI (`1280x720`), scripted gameplay (`--frames 180 --script-play`)
- **Sample Size**: 180 frames

| Metric | Measured Value | Budget / Requirement | Status |
|---|---|---|---|
| Average Render Time | `6.74 ms` | `<= 16.67 ms` (60 FPS) | PASS |
| P95 Render Time | `7.23 ms` | `<= 16.67 ms` | PASS |
| Max Frame Render Time | `11.94 ms` | `<= 16.67 ms` | PASS |
| Average Draw Calls / Frame | `314` | `< 500` | PASS |
| Average Triangles / Frame | `116,092` | — | PASS |
| Editor / ImGui DLL Dependencies (`dumpbin`) | None (`SDL3.dll`, `spdlog.dll`, `fmt.dll`, `WS2_32.dll`, CRT/Win32 only) | Zero ImGui/Editor deps | PASS |

## Evidence Files
- [menu.png](file:///D:/dev/GameEngine/docs/evidence/games/apex_drop/menu.png)
- [arsenal.png](file:///D:/dev/GameEngine/docs/evidence/games/apex_drop/arsenal.png)
- [glider.png](file:///D:/dev/GameEngine/docs/evidence/games/apex_drop/glider.png)
- [gameplay.png](file:///D:/dev/GameEngine/docs/evidence/games/apex_drop/gameplay.png)
- [gameplay.gif](file:///D:/dev/GameEngine/docs/evidence/games/apex_drop/gameplay.gif)
- [golden_apex.png](file:///D:/dev/GameEngine/docs/evidence/games/apex_drop/golden_apex.png)
