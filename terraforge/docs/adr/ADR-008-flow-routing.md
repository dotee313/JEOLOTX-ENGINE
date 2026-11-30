# ADR-008: D8 flow accumulation, Voronoi plates and river channels

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M1

## Context

Rivers must follow actual downhill paths, widen with accumulated flow, carve
terrain, and form lakes in basins. Mountain chains need a causal explanation,
not scattered bumps. Both must be deterministic and cheap enough for large worlds.

## Decision

- `Tectonics.hpp` assigns each tile a plate id from a jittered Voronoi lattice
  (~96 tiles per cell). Boundary tiles receive ridged uplift or rift lowering,
  producing continuous chains.
- `Hydrology.hpp` sorts tiles by descending elevation and performs D8 flow
  accumulation in one pass. Sinks become lakes; flow is log-normalized into
  `Tile::flow`; tiles above `riverThreshold` get `Tile::river = 1` and a small
  additional elevation cut.
- `TerrainGenerator.hpp` composes: domain warp → plates → erosion → hydrology →
  continuous biome weights. Flags in `TerrainOptions` allow A/B comparisons.

## Consequences

- River width/foam and lake placement in the renderer derive from the same data
  that terrain simulation uses; no separate decorative river layer exists.
- Flow fields enable later milestones: water access for settlements, trade
  route costs, and border influence following river valleys.
- Sinks are explicitly handled so flat basins do not break accumulation.
- Tectonic plate ids are stored on tiles for rendering and future earthquakes.
