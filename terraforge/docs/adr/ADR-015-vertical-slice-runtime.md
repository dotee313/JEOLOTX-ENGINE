# ADR-015: Playable vertical slice as a headless-first desktop app

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M6

## Context

The non-negotiable outcome is a playable slice demonstrating terrain, politics,
and borders. CI machines have no display or GPU, and the existing engine ships
desktop and Android targets separately.

## Decision

`apps/tf_god_sim.cpp` implements a single C++20 application with two front
ends: a headless command/render mode used by CI (writes PNG snapshots and a
text report), and an optional X11 window with keyboard/mouse controls for local
play. Both drive the same `Simulation` instance and the same renderer pipeline.
No mobile packaging or GPU backend is added in the vertical slice.

## Consequences

- CI can prove playability deterministically by replaying a scripted command
  list and comparing reports/PNGs.
- Local players get camera pan/zoom, tile inspection, pause/speed, god tools,
  war/revolution triggers, and save/load in one binary.
- The UI layer is thin; all meaningful behaviour remains in testable headers.
- Vulkan/Metal/D3D12 and Android can be added later behind the existing `IRHI`.
