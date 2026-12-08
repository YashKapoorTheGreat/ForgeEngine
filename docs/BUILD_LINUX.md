# Linux Build Guide (`linux-gcc` / `linux-clang-asan`)

**Verification Status**: **UNVERIFIED LOCALLY** (developed and tested on a Windows host; steps below reflect `.github/workflows/ci-desktop.yml`, `CMakePresets.json`, and `vcpkg.json` and await local Linux verification).

---

## 1. Prerequisites (`ubuntu-24.04` / Debian-based)

Install compiler toolchains, Ninja, X11/Wayland headers (for SDL3 + Vulkan), Vulkan dev headers, and vcpkg dependencies matching `.github/workflows/ci-desktop.yml`:

```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential cmake ninja-build pkg-config git curl zip unzip tar \
  clang gcc g++ \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev \
  libwayland-dev libxkbcommon-dev libgl1-mesa-dev libvulkan-dev vulkan-tools
```

- **CMake**: `>= 3.25`
- **Compiler**: GCC `13+` (`linux-gcc`) or Clang `17+` with ASan/UBSan runtimes (`linux-clang-asan`), supporting C++20.
- **vcpkg**: Clone `https://github.com/microsoft/vcpkg.git`, run `./bootstrap-vcpkg.sh`, and export `VCPKG_ROOT=/path/to/vcpkg`.
- **Vulkan GPU/Loader**: Active Vulkan ICD (Mesa RADV/ANV, NVIDIA proprietary, or `mesa-vulkan-drivers` / Lavapipe `VK_ICD_FILENAMES` for headless CI software rendering).

---

## 2. Step-by-Step Build & Test Commands (**UNVERIFIED**)

```bash
# 1. Clone repository
git clone https://github.com/YashKapoorTheGreat/ForgeEngine.git
cd ForgeEngine

# 2. Ensure VCPKG_ROOT is set (example)
export VCPKG_ROOT="$HOME/vcpkg"

# 3. Standard Release-with-debug-info GCC build
cmake --preset linux-gcc
cmake --build --preset linux-gcc
ctest --preset linux-gcc --output-on-failure
```

### Sanitizer Build (`ASan` + `UBSan`)

```bash
cmake --preset linux-clang-asan
cmake --build --preset linux-clang-asan
ctest --preset linux-clang-asan --output-on-failure
```

*(Note: `Sanitizers.cmake` also defines `FORGE_ENABLE_TSAN`, which can be toggled with `-DFORGE_ENABLE_TSAN=ON` on a non-ASan build directory.)*

---

## 3. Running Executables (**UNVERIFIED**)

Run from the repository root:

```bash
./build/linux-gcc/editor/forge_editor
./build/linux-gcc/games/blockforge/forge_blockforge
./build/linux-gcc/games/peak_climber/forge_peak_climber
./build/linux-gcc/games/metro_dash/forge_metro_dash
./build/linux-gcc/games/hollowveil/forge_hollowveil
./build/linux-gcc/games/apex_drop/forge_apex_drop
```

---

## 4. Common Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| `SDL3` configure fails missing Wayland or X11 libs | Missing system dev headers required by `sdl3[vulkan]` | Re-run the `apt-get install` block above (especially `libwayland-dev`, `libxkbcommon-dev`, `libx11-dev`) |
| `VCPKG_ROOT` preset expansion error | `VCPKG_ROOT` unset in environment | Export `VCPKG_ROOT=/path/to/vcpkg` and remove stale `build/linux-*` before reconfiguring |
| Vulkan tests fail in headless CI without GPU | No `DISPLAY` / Vulkan ICD found | Run with `xvfb-run -a ctest --preset linux-gcc` and install `mesa-vulkan-drivers` (`lavapipe` software ICD) |
| GCC/Clang `-Werror=conversion` or `-Werror=shadow` failure | Strict flags in `cmake/CompilerWarnings.cmake` | Cast explicitly cleanly and avoid shadowed local variables |
