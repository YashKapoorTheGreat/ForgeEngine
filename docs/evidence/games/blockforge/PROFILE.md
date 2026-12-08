# Blockforge — Frame Timing & Binary Profile

- **Build Configuration**: Windows MSVC (`Release` / `windows-msvc`), Vulkan RHI (`1280x720`), scripted gameplay (`--frames 180 --script-play`)
- **Sample Size**: 180 frames

| Metric | Measured Value | Budget / Requirement | Status |
|---|---|---|---|
| Average Render Time | `9.06 ms` | `<= 16.67 ms` (60 FPS) | PASS |
| P95 Render Time | `9.98 ms` | `<= 16.67 ms` | PASS |
| Max Frame Render Time (initial 49-chunk GPU upload burst) | `33.01 ms` | `<= 16.67 ms` steady | NOTE (steady P95 `9.98 ms`) |
| Average Draw Calls / Frame | `309` | `< 500` | PASS |
| Average Triangles / Frame | `525,606` | — | PASS |
| Editor / ImGui DLL Dependencies (`dumpbin`) | None (`SDL3.dll`, `fmt.dll`, `spdlog.dll`, CRT/Win32 only) | Zero ImGui/Editor deps | PASS |

## Evidence Files
- [menu.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/menu.png)
- [crafting.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/crafting.png)
- [gameplay.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/gameplay.png)
- [gameplay.gif](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/gameplay.gif)
- [golden_blockforge.png](file:///D:/dev/GameEngine/docs/evidence/games/blockforge/golden_blockforge.png)
