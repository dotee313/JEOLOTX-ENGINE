# ADR-014: Distance-based simulation LOD over chunks

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M6

## Context

The brief requires 2048×2048 worlds and near-infinite maps with 20 Hz
simulation, but most tiles never need full per-tick work. Chunks already own
simulation state (ADR-003), so LOD can be scheduled per chunk.

## Decision

`SimScheduler` assigns each chunk an update period: 1 tick for chunks near the
camera or player attention, 4 ticks for mid-distance, 16 ticks for far chunks,
and statistical aggregation (representative tile sampling) for very distant
chunks. Terrain generation and erosion remain one-off full-world passes;
ongoing economy, control decay, and migration use the schedule. The camera
position is supplied by the UI each frame.

## Consequences

- Simulation cost grows with visible/attended area rather than total map size.
- Cross-chunk propagation (rivers, borders, armies) is evaluated on any chunk
  that ticks, using cached neighbour state, so no system freezes.
- LOD is deterministic given the same camera trace.
- Visuals stay full-resolution from cached tile data; only simulation thins out.
