# ADR-002: Header-only, dependency-free C++20 simulation core

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Milestone 0 must establish the shared vocabulary (`World`, `Chunk`, `Tile`,
`Entity`) that later milestones (erosion, factions, borders, LOD) will extend.
The brief requires minimal dependencies and portability across Windows, Linux,
and macOS CI runners.

## Decision

Core types are header-only under `include/terraforge/core/`, use only the C++20
standard library, and are exposed through an `INTERFACE` CMake target `tf_core`.
No third-party maths, noise, ECS, or serialization library is vendored.

## Consequences

- Tests and applications compile the same headers, so API drift is impossible.
- CI needs no dependency installation for the core.
- Larger translation units and longer compile times are accepted; the core will
  be split into compiled units only if profiling or build times demand it.
- All headers must remain self-contained (include what they use).
