# ADR-0002: Package Management via vcpkg Manifest Mode

- **Status**: Accepted
- **Date**: 2026-12-07

## Context
Forge depends on ~20 C/C++ libraries across Windows, Linux, macOS, and Android.

## Decision
Use **vcpkg** in manifest mode (`vcpkg.json` at the repo root) integrated with CMake presets (`CMAKE_TOOLCHAIN_FILE`).

## Consequences
- **Pros**: First-class CMake integration, deterministic dependency versions via `builtin-baseline`, binary caching in GitHub Actions, and built-in Android NDK triplets (`arm64-android`).
- **Cons**: Initial cold build compiles dependencies from source (mitigated by CI binary caching).
