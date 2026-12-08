# macOS Build Guide (`macos`)

**Verification Status**: **UNVERIFIED LOCALLY** (developed and tested on a Windows host; steps below reflect `.github/workflows/ci-desktop.yml`, `CMakePresets.json`, and `vcpkg.json` and await macOS verification).

---

## 1. Prerequisites

1. **Xcode Command Line Tools** (AppleClang with C++20 support):
   ```bash
   xcode-select --install
   ```
2. **CMake (`>= 3.25`), Ninja, Git**:
   ```bash
   brew install cmake ninja git
   ```
3. **Vulkan SDK / MoltenVK**:
   - Forge renders via Vulkan; on macOS, install the **LunarG Vulkan SDK for macOS** (which provides `libMoltenVK.dylib` and Vulkan loader ICDs) and source `setup-env.sh`, or ensure `VULKAN_SDK` / `VK_ICD_FILENAMES` points to `MoltenVK_icd.json`.
4. **vcpkg**:
   - Clone `https://github.com/microsoft/vcpkg.git`, run `./bootstrap-vcpkg.sh`, and export `VCPKG_ROOT`.

---

## 2. Step-by-Step Build & Test Commands (**UNVERIFIED**)

```bash
# 1. Clone repository
git clone https://github.com/YashKapoorTheGreat/ForgeEngine.git
cd ForgeEngine

# 2. Configure environment
export VCPKG_ROOT="$HOME/vcpkg"
# Source LunarG Vulkan SDK env if installed to ~/VulkanSDK/<ver>:
# source "$HOME/VulkanSDK/1.4.x.x/setup-env.sh"

# 3. Configure, build, and test
cmake --preset macos
cmake --build --preset macos
ctest --preset macos --output-on-failure
```

---

## 3. Running Executables (**UNVERIFIED**)

```bash
./build/macos/editor/forge_editor
./build/macos/games/blockforge/forge_blockforge
```

---

## 4. Common Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| `vkCreateInstance` returns `VK_ERROR_INCOMPATIBLE_DRIVER` at runtime | Missing MoltenVK ICD or un-sourced Vulkan SDK environment | Install LunarG Vulkan SDK for macOS and set `VK_ICD_FILENAMES` / `DYLD_LIBRARY_PATH` via `setup-env.sh` |
| AppleClang `vcpkg` triplet mismatch on Apple Silicon | Default triplet may need explicit `-DVCPKG_TARGET_TRIPLET=arm64-osx` vs Intel `x64-osx` | Pass `-DVCPKG_TARGET_TRIPLET=arm64-osx` if building natively on M-series Macs without Rosetta |
| `-Werror` warnings on newer Xcode AppleClang versions | New compiler diagnostics in `CompilerWarnings.cmake` | Update offending narrowing conversion or shadow warning, or file a report |
