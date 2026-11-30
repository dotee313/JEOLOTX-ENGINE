# ADR-003: 64×64 chunked world with per-chunk simulation ownership

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

The target world is at least 2048×2048 tiles with near-infinite maps. A flat
2D array prevents streaming, culling, and distance-based simulation LOD, all of
which are explicit requirements in the brief.

## Decision

`World` stores a vector of `Chunk` objects; each `Chunk` owns a fixed
`64×64` array of `Tile`. World dimensions are rounded up to whole chunks, and
`tileAt(x, y)` resolves the chunk then the local coordinate. Cross-chunk effects
(borders, armies, rivers) are designed as propagation passes over neighbouring
chunks from the start. The fixed 20 Hz simulation tick is reserved in the
architecture; Milestone 0 establishes storage and deterministic generation
only.

## Consequences

- 2048×2048 maps are 32×32 = 1024 chunks; culling and LOD can operate per chunk.
- Neighbour lookups are two hops instead of one; a fast path may be added later.
- Memory is higher than a packed array (a `Tile` carries biome weights), so
  compression/sparse chunks will be revisited before very large worlds ship.
- Chunk coordinates are part of the public API, so save format v1 can be
  chunk-based from day one.
