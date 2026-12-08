# ADR-0001: Platform Abstraction Layer via SDL3

- **Status**: Accepted
- **Date**: 2026-12-07

## Context
Forge targets Windows (Win32), Linux (X11 + Wayland), macOS (Cocoa), and Android (NDK NativeActivity/GameActivity). Writing and maintaining four separate windowing, input, DPI, clipboard, and touch-event backends from scratch would delay Phase 1 significantly and introduce platform-specific bugs.

## Decision
Use **SDL3** (Zlib license) as the underlying window, input, and OS-event backend inside `forge_platform`, while exposing a clean Forge C++20 interface (`forge::platform::Window`, `InputState`, `VFS`) so upper layers never include `<SDL3/SDL.h>`.

## Consequences
- **Pros**: Native support for Win32, X11, Wayland, Cocoa, and Android GameActivity out of the box; unified gamepad and multi-touch APIs; Vulkan surface creation (`SDL_Vulkan_CreateSurface`) on all 4 platforms.
- **Cons**: Slight binary size overhead (~1-2 MB); we must track SDL3 vcpkg updates.
