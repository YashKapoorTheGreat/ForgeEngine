# Windows Build Guide (`windows-msvc` / `windows-clang`)

**Verification Status**: **VERIFIED** on Microsoft Windows 11 Home (`10.0.26200`) with Visual Studio 2026 (`MSVC 19.51.36248`, `x64`), Ninja `1.13.2`, CMake `4.3.1-msvc1`, and Visual Studio's bundled `vcpkg`.

---

## 1. Prerequisites

1. **Git** and **Visual Studio 2022 / 2026** (or Build Tools) with **Desktop development with C++** (MSVC x64, Windows 10/11 SDK, CMake `>= 3.25`, Ninja, and `vcpkg`).
2. **Vulkan Driver / Loader**: An up-to-date GPU driver supporting Vulkan 1.2+ (no standalone LunarG Vulkan SDK install is required just to compile because `vulkan-headers` and `volk` come via `vcpkg`; install the **Vulkan SDK** only if regenerating SPIR-V shaders via `scripts/compile_shaders.py` / `glslc`).
3. **Environment Variable `VCPKG_ROOT`**:
   - Must point to a `vcpkg` checkout containing `scripts/buildsystems/vcpkg.cmake` (e.g., Visual Studio's `C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg`, or a standalone clone of `https://github.com/microsoft/vcpkg.git`).
4. **Disk Space**: ~**2.5 GB** for `build/windows-msvc` (including `vcpkg_installed/x64-windows` + compiled targets), plus ~**1–2 GB** in `%LOCALAPPDATA%\vcpkg` cache on a clean machine.

---

## 2. Step-by-Step Build & Test Commands

Open **"x64 Native Tools Command Prompt for VS"** or import `VsDevCmd.bat -arch=x64` into PowerShell so `cl.exe`, `cmake.exe`, and `ninja.exe` are on `PATH`:

```powershell
# 1. Clone the repository
git clone https://github.com/YashKapoorTheGreat/ForgeEngine.git
cd ForgeEngine

# 2. Load VS C++ x64 environment (adjust VS year/edition path if using VS 2022)
$vsDevCmd = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\Visual Studio\DevShell\Microsoft.VisualStudio.DevShell.dll"
# Or from cmd.exe: call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"

# 3. Point VCPKG_ROOT to your vcpkg checkout (VS bundled example shown; bootstrap standalone vcpkg if absent)
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"

# 4. Configure (fetches & builds 18 manifest dependencies via vcpkg on first configure)
cmake --preset windows-msvc

# 5. Build all libraries, editor, examples, 5 games, and 2 test binaries
cmake --build --preset windows-msvc

# 6. Run automated unit + golden-image Vulkan integration tests (47 tests)
ctest --preset windows-msvc --output-on-failure
```

*(For Clang-CL on Windows, replace `windows-msvc` with `windows-clang`, ensuring LLVM/Clang-CL toolset is installed in Visual Studio.)*

---

## 3. Running Executables

Run binaries from the **repository root** so relative asset paths (`assets/fonts/`, `editor/assets/`) resolve cleanly:

```powershell
# Standalone Editor
.\build\windows-msvc\editor\forge_editor.exe

# Standalone Games
.\build\windows-msvc\games\peak_climber\forge_peak_climber.exe
.\build\windows-msvc\games\metro_dash\forge_metro_dash.exe
.\build\windows-msvc\games\hollowveil\forge_hollowveil.exe
.\build\windows-msvc\games\blockforge\forge_blockforge.exe
.\build\windows-msvc\games\apex_drop\forge_apex_drop.exe

# Engine Examples
.\build\windows-msvc\examples\hello_triangle\forge_hello_triangle.exe
.\build\windows-msvc\examples\pbr_demo\forge_pbr_demo.exe
.\build\windows-msvc\examples\sandbox_demo\forge_sandbox_demo.exe
```

---

## 4. Common Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| `CMAKE_TOOLCHAIN_FILE ... /scripts/buildsystems/vcpkg.cmake not found` | `$env:VCPKG_ROOT` is unset or empty in your shell | Set `$env:VCPKG_ROOT` to your `vcpkg` root (and delete `build\windows-msvc` before re-running `cmake --preset windows-msvc`) |
| `cl` or `ninja` is not recognized | Standard PowerShell/CMD lacks VS Dev environment | Run inside *x64 Native Tools Command Prompt* or run `vcvars64.bat` / add VS CMake+Ninja bin directory to `PATH` |
| `CreateVulkanSurface` / `vkCreateInstance` failure in integration tests | Missing/outdated GPU Vulkan ICD or RDP virtual adapter | Update Intel/NVIDIA/AMD GPU drivers; run directly in a desktop session with hardware Vulkan support |
| Hybrid laptop picks integrated GPU (`Intel UHD`) instead of `NVIDIA RTX` | `VulkanDevice::SelectPhysicalDevice()` picks first enumerated adapter (`GPU0`) | Configure Windows Graphics Settings (`Settings -> System -> Display -> Graphics`) for High Performance GPU on the `.exe` |
| Cold `vcpkg` build stalls downloading archives | Network timeout or proxy on GitHub release archives | Retry `cmake --preset windows-msvc`; `vcpkg` resumes cached downloads |
| Warning-as-error `/WX` failure after editing code | Strict `/W4 /WX` warnings enabled on every target | Fix all unused parameters (`[[maybe_unused]]`), narrowing conversions, or uninitialized fields cleanly |
