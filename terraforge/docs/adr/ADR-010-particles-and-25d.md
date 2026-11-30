# ADR-010: Data-driven particles and a projection-only 2.5D mode

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M2

## Context

Smoke, dust, sparks, rain and snow are required, plus an optional beauty-shot
2.5D mode with parallax and shadows. The engine has no GPU backend yet and must
stay portable across three CI platforms.

## Decision

`ParticleSystem` stores plain `Particle` records updated by fixed-step `update(dt)`
with deterministic drift seeded per emission. `IsoProjector` is a pure projection
helper (`sx=(x-y)*tileW/2`, `sy=(x+y)*tileH/2-elevation*heightScale`) used by the
renderer; it does not duplicate simulation data. Water animation and bloom are
deterministic functions of a time parameter.

## Consequences

- Particle and weather state can be saved/loaded as a compact record array.
- 2.5D is a rendering mode, not a second world representation; simulation stays
  tile-based and identical in both modes.
- A future Vulkan/Metal backend replaces the rasterisation, not the projection.
- Particle count is capped to bound CPU cost in large worlds.
