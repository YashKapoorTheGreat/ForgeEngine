# Contributing to Forge Engine

## Coding Standards
- **C++20** with RAII everywhere. No raw owning `new`/`delete`.
- Zero warnings policy: `/W4 /WX` (MSVC) and `-Wall -Wextra -Wpedantic -Werror` (Clang/GCC).
- Formatting: `.clang-format` (run before committing).
- Static analysis: `.clang-tidy` clean.
- Public headers must have Doxygen docstrings (`/// @brief ...`).

## Workflow
1. Check `docs/PROGRESS.md` for current phase and active tasks.
2. Follow strict phase gates: do not start next-phase features until current exit criteria pass.
3. Every new dependency must be added to `vcpkg.json` and audited in `THIRD_PARTY.md`.
4. Run unit tests (`ctest`) and formatting checks after every substantial change.
