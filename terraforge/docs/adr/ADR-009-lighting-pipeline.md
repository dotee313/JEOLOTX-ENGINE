# ADR-009: Height-derived normals and time-of-day lighting in software

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M2

## Context

The brief demands mountain shadows at dawn/dusk, dappled forest light, normal-
mapped terrain and colour grading, while the renderer currently targets a CPU
framebuffer with an optional X11 presentation path.

## Decision

Lighting is computed per tile from central differences of `Tile::elevation`:
a sun vector from `SunState` (azimuth/altitude/phase) produces hillshade, and
neighbour height differences produce baked ambient occlusion. `Lighting::timeOfDayTint`
and `PostFX::grade` apply warm dawn/dusk and cool night grading. Forest weight
adds dappled modulation. All values are deterministic functions of world data
and sun state — no per-frame randomness.

## Consequences

- The same height field drives erosion, rivers, and lighting, so shadows agree
  with actual terrain rather than being decorative.
- A GPU backend can reuse the same `SunState` and replace the shading kernel.
- Night and dawn frames are reproducible from a frame number, enabling CI
  visual regression tests.
- Software lighting costs a few arithmetic operations per tile per frame.
