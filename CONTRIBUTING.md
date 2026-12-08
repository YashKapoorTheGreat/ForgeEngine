# Contributing to Forge Engine

Thank you for contributing to **Forge Engine**. Please review the engineering standards, tooling setup, and testing gates below before opening a pull request.

*(A compact checklist is also kept in [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md).)*

---

## 1. Repository Setup

1. Follow the platform build guide for your OS:
   - [Windows Build Guide](docs/BUILD_WINDOWS.md) (verified locally on MSVC 19.51)
   - [Linux Build Guide](docs/BUILD_LINUX.md) (CI-configured, locally unverified on non-Linux host)
   - [macOS Build Guide](docs/BUILD_MACOS.md) (CI-configured, locally unverified on non-macOS host)
   - [Android Build Guide](docs/BUILD_ANDROID.md) (arm64 cross-compile + APK packaging verified; on-device launch unverified)
2. Ensure all code builds with strict warnings enabled (`cmake/CompilerWarnings.cmake`):
   - **MSVC**: `/W4 /WX /permissive- /utf-8 /wd4100`
   - **GCC / Clang**: `-Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wsign-conversion`

---

## 2. C++20 Code Style & Static Analysis

- **Language Standard**: C++20 (`CMAKE_CXX_STANDARD 20`, extensions `OFF`).
- **Ownership & RAII**: Do not introduce raw owning `new`/`delete`. Prefer `std::unique_ptr`, `std::shared_ptr` (for shared immutable cache resources), containers, and RAII wrappers.
- **Formatting (`.clang-format`)**:
  - `BasedOnStyle: LLVM`, `IndentWidth: 4`, `UseTab: Never`, `ColumnLimit: 100`, `BreakBeforeBraces: Attach`, `SortIncludes: CaseSensitive`, `Standard: c++20`.
  - Run `clang-format -i` on modified `.cpp` / `.hpp` files before committing.
- **Static Analysis (`.clang-tidy`)**:
  - Configured checks cover `bugprone-*`, `clang-analyzer-*`, `cppcoreguidelines-*`, `modernize-*`, `performance-*`, and `readability-*` across `^(engine|editor|games|tests)/`.
- **Docstrings**: Public headers under `engine/*/include/` should document classes, structs, enums, and methods with Doxygen `/// @brief ...` comments (matching `Doxyfile`).

---

## 3. Dependency & Asset Rules

- **No Copyleft Dependencies**: Only permissive licenses (`MIT`, `BSD`, `Zlib`, `Apache-2.0`, `BSL-1.0`, `Unlicense`/`MIT-0`, Public Domain) are allowed.
- Every new external dependency must:
  1. Be added to `vcpkg.json`.
  2. Be documented with its license and integration purpose in [THIRD_PARTY.md](THIRD_PARTY.md).
- **No Copyrighted Third-Party Assets**: Games in `games/` are original genre-inspired titles using procedural geometry, synthesized audio, and original assets. Do not commit copyrighted names, logos, textures, models, or soundtracks.
- **No Editor Coupling in Games**: Targets under `games/` must never link Dear ImGui, `ImGuizmo`, or `editor/` code.

---

## 4. Verification Before Pushing

Run the full test suite (all `47` tests, including golden-image integration tests) from a clean or updated build:

```bash
cmake --build --preset <your-preset>
ctest --preset <your-preset> --output-on-failure
```

For shader edits under `engine/render/shaders/*.vert` or `*.frag`, recompile SPIR-V headers via the Vulkan SDK `glslc` wrapper:

```bash
python scripts/compile_shaders.py
```

On Linux/macOS, also validate memory safety with Clang sanitizers:

```bash
cmake --preset linux-clang-asan
cmake --build --preset linux-clang-asan
ctest --preset linux-clang-asan --output-on-failure
```

---

## 5. Honest Documentation Standard

- Update [docs/AUDIT.md](docs/AUDIT.md) and the affected game's design doc in `docs/games/` whenever a `MISSING` or `PARTIAL` subsystem becomes `REAL`.
- Never mark a platform, feature, or test as passing without running it cleanly after the final edit and committing verifiable evidence under `docs/evidence/` when visual behavior changes.
