# ADR-0004: Shader Pipeline Using GLSL + SPIR-V + SPIRV-Cross

- **Status**: Accepted
- **Date**: 2026-12-07

## Context
Forge targets Vulkan 1.3 (Windows, Linux, Android), MoltenVK/Metal (macOS), and OpenGL ES 3.0+ (Android fallback & headless CI).

## Decision
Author engine shaders in **GLSL 450**, compile to **SPIR-V** via `glslang` (offline tool + runtime dev reload), and use **SPIRV-Cross** to emit GLSL ES 3.00 for the OpenGL ES 3 fallback (and MSL if a native Metal backend is added later).

## Consequences
- **Pros**: Single shader source language; SPIR-V is native to Vulkan and MoltenVK; SPIRV-Cross provides reflection metadata (descriptor bindings, push constants) automatically.
- **Cons**: Requires maintaining Vulkan-style binding conventions compatible with GLES3 limits (e.g., max 16 texture units on mobile).
