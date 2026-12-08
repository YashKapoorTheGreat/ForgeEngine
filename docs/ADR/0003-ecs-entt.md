# ADR-0003: ECS Implementation via EnTT

- **Status**: Accepted
- **Date**: 2026-12-07

## Context
Forge needs a data-oriented Entity-Component-System supporting fast iteration, sparse/dense component storage, tags, and runtime reflection for the Editor Inspector and Scene Serializer.

## Decision
Adopt **EnTT** (MIT license) wrapped behind `forge::ecs::Registry` and `forge::ecs::Entity`.

## Consequences
- **Pros**: Industry-proven sparse-set ECS with O(1) lookup, cache-friendly views/groups, zero heap overhead per empty entity, and built-in `entt::meta` support for editor inspection.
- **Cons**: Header-only compile-time cost (mitigated by explicit template instantiations and PIMPL/wrapper boundaries in `forge_core`).
