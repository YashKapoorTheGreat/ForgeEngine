# Forge Editor Guide (`forge_editor`)

**`forge_editor`** is the standalone Dear ImGui (docking) + ImGuizmo scene and asset workbench for Forge Engine. It links against the runtime engine modules while remaining strictly isolated from standalone game executables.

![Forge Editor Full Layout](evidence/editor/editor_full.png)

---

## 1. Launching the Editor

After building the `windows-msvc` preset (or another desktop preset):

```powershell
.\build\windows-msvc\editor\forge_editor.exe
```

Optional CLI flags implemented in `editor/src/main.cpp`:
- `--frames N` — Run for `N` frames and exit cleanly.
- `--script-demo` — Run the deterministic orbit/PIE inspection script.
- `--screenshot-ui <path.png>` — Dump the full editor UI render target to PNG on exit.
- `--screenshot-vp <path.png>` — Dump the 3D scene viewport render target to PNG on exit.

On startup, `EnsureShowcaseAssets` creates (if absent) procedural WAV audio (`ambient_synth.wav`, `beacon_tone.wav`) and the PBR glTF 2.0 model (`editor/assets/models/forge_visor.gltf` + `.bin` + 5 PBR PNG maps), loads `editor/assets/fonts/` (`Roboto-Medium.ttf`, `Cousine-Regular.ttf`), restores `editor/assets/editor_layout.ini`, and populates the Showcase Scene.

---

## 2. Workspace Panels & Docking

The default layout (`editor_layout.ini`) arranges six primary panels around the central 3D viewport:

1. **Menu Bar & Play Toolbar (Top)**:
   - **File**: `New Showcase Scene`, `Save Scene` (`showcase.fscene.json`), `Load Scene`.
   - **Edit**: `Undo` (`Ctrl+Z`), `Redo` (`Ctrl+Y`).
   - **View**: Toggle visibility / focus for docked panels.
   - **Play-In-Editor (PIE)**: `Play` (switches to `Play / Pause / Resume / Stop`).
2. **Scene Hierarchy (Left)**:
   - Lists all entities in `forge::ecs::Registry` using `TagComponent` and parent-child `HierarchyComponent`.
   - **+ Add** menu: `PBR Cube`, `PBR Sphere`, `Physics Crate` (with `RigidBody3DComponent` + `BoxCollider3DComponent`), `Point Light`, `Particle Emitter`.
   - **Drag-and-Drop**: Drag an entity row onto another entity to reparent it (recorded onto `UndoStack`), or unparent back to Root via context menu.
   - **Context Menu**: `Duplicate`, `Rename`, `Unparent to Root`, `Delete`.
3. **Viewport (Center)**:
   - Displays the offscreen HDR PBR Vulkan render texture (`960x540` initial size / resizable) with live FPS, Draw Calls, Triangle count, and active Particle count HUD.
   - **Transform Gizmo Toolbar**: `Move (W)`, `Rotate (E)`, `Scale (R)`, coordinate space toggle `World / Local (X)`, and Grid/Angle `Snap`.
   - **Entity Selection**: Left-click inside the viewport performs a 1-pixel GPU ID buffer readback (`PickEntityAtPixel`) and draws an orange outline around the selected entity.
4. **Inspector (Right)**:
   - Edits the selected entity's `TagComponent` name and `Transform` (`Position`, `Rotation`, `Scale` — transform changes can be undone/redone).
   - **Mesh & PBR Material**: Material preset selector (`default`, `grid`, `metal_plate`, `gltf`), Base Color, Emissive, `Metallic`, `Roughness`, `AO Strength`, `UV Scale`, `Cast Shadow`.
   - **Component Editors**: `LightComponent`, `CameraComponent`, `ParticleEmitterComponent` (with 1-click preset buttons: `Fire`, `Smoke`, `Sparks`, `Explosion`, `Rain`, `Magic`), `AudioSourceComponent` (`Play Sound`), `SkinnedAnimatorComponent` (`Playing` checkbox), plus `Save As Prefab` (writes `.fprefab.json`).
5. **Bottom Tab Dock**:
   - **Asset Browser**: Browses `editor/assets/` (`audio/`, `fonts/`, `models/`, `prefabs/`, `scenes/`). Click scenes to load or drag `FORGE_ASSET_PATH` items into the viewport to instantiate models/prefabs.
   - **Console**: Displays buffered `spdlog` log entries with severity filtering.
   - **Audio Mixer**: Master / Bus volume controls, `Play Music` / `Stop Music`, `Play 440Hz Tone`, and a 96-point waveform preview (`AudioEngine::LoadWaveformPreview`).
   - **Tilemap Editor**: Edits 2D `TilemapData` grids with palette selection and JSON save/load.
   - **Profiler & Export**: Displays the `120`-frame `ProfilerHistory` graph (`AverageMs()`, `AverageFps()`), `Export Target` selector (`Windows`, `Linux`, `MacOS`, `AndroidAPK`), and `Export Build` button.

---

## 3. Viewport Camera & Keyboard Shortcuts

| Action | Shortcut | Notes |
|---|---|---|
| **Fly Camera** | Hold `RMB` + `WASD` (`E`/`Q` Up/Down) | Orbit/rotate view with `RMB` + Mouse; adjust `flySpeed` with Mouse Wheel |
| **Orbit Selection / Pivot** | Hold `Alt` + `LMB` Drag | Smooth exponential damping (`ViewportCamera`) |
| **Pan Camera** | Hold `MMB` Drag | Pans along camera right/up vectors |
| **Zoom Camera** | Mouse Wheel | Scales orbit distance (`[1.0, 120.0]`) |
| **Focus Selected Entity** | `F` | Smoothly frames selected entity world position |
| **Gizmo Mode** | `W` / `E` / `R` | Translate / Rotate / Scale (when `RMB` is not held) |
| **Local / World Toggle** | `X` | Toggles `ImGuizmo::LOCAL` vs `ImGuizmo::WORLD` |
| **Pick Entity** | `LMB` Click | GPU entity ID buffer click-pick in viewport |
| **Duplicate Selected** | `Ctrl+D` | Clones selected entity in registry |
| **Undo / Redo** | `Ctrl+Z` / `Ctrl+Y` | Backed by `forge::editor::UndoStack` |

---

## 4. Play-In-Editor (PIE) Workflow

1. Click **Play** in the top toolbar (or trigger PIE in demo mode):
   - `CapturePieSnapshot` serializes the entire scene JSON plus live physics (`RigidBody3DComponent`, colliders, `CharacterController3DComponent`), particles, audio sources, and animators.
   - Starts `PhysicsWorld3D` simulation (e.g., toppling/settling physics crate stacks), animates `SkinnedAnimatorComponent`, and plays music/spatial `AudioSourceComponent` cues (`Space` toggles playback/simulation test triggers where configured).
2. Click **Pause** / **Resume** to freeze/unfreeze `PhysicsWorld3D`, `ParticleSystem`, and `AnimationSystem`.
3. Click **Stop**:
   - Stops PIE music and spatial voices (`audio.StopMusic()`, `audio.StopSource`).
   - `RestorePieSnapshot` restores all transforms and components cleanly back to their pre-Play Edit state.

---

## 5. Undo/Redo, Prefabs & Target Export

- **Undo/Redo**: Hierarchy drag-reparenting and Inspector/Gizmo transform edits push `LambdaCommand` entries onto `UndoStack`. Use `Ctrl+Z` / `Ctrl+Y` or the **Edit** menu.
- **Prefabs**: Select any entity and click **Save As Prefab** in the Inspector (`PrefabSerializer::SaveEntityPrefab`). Instantiate saved prefabs by dragging them from the **Asset Browser** into the viewport.
- **Target Exporter (`Profiler & Export` tab)**:
  - Calls `TargetExporter::ExportProject("ForgeShowcase", "build/exported_game", target, registry)`.
  - Writes `assets/main.fscene.json`, `forge_export.json`, and target-specific scaffolding:
    - `Windows`: `build_windows.ps1` (`cmake --preset windows-msvc; cmake --build --preset windows-msvc`)
    - `Linux`: `build_linux.sh` (`cmake --preset linux-gcc && cmake --build --preset linux-gcc`)
    - `MacOS`: `build_macos.sh` (`cmake --preset macos && cmake --build --preset macos`)
    - `AndroidAPK`: `AndroidManifest.xml` (`minSdkVersion="26"`, `targetSdkVersion="34"`)
  - *(Note: `TargetExporter` stages scene assets, manifests, and build helper scripts; compiling an executable/APK still requires running CMake/Gradle for that target.)*
