# ADR-007: Droplet hydraulic erosion as a mandatory generation pass

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M1

## Context

The brief rejects the "Perlin noise with three layers" baseline: mountains must
have ranges, valleys, alluvial fans, and sediment deposition. A purely analytic
noise function cannot produce drainage-consistent valleys. WorldBox has no
erosion pass; this engine must.

## Decision

`Erosion.hpp` runs a deterministic droplet pass over the elevation field after
base/tectonic generation. Each droplet starts at a hashed position, follows the
bilinear downhill gradient, erodes preferentially from high slopes, carries
sediment, and deposits it when the path flattens or reaches a basin. Droplet
count is specified per 64×64 chunk (`TerrainOptions::dropletsPerChunk`, default
384), so runtime scales with world size and remains bounded for 2048² maps.

## Consequences

- Valleys and fans are geometrically consistent with the height field rather
  than painted on; rivers generated afterwards inherit credible paths.
- Erosion is a CPU pass over chunk data; it is deterministic and parallelisable
  per chunk with a seeded hash, but M1 runs it serially for reproducibility.
- The pass mutates `Tile::elevation`; `Tile::moisture` is nudged where sediment
  is deposited. M0's `World::generate(seed)` remains unchanged for regression.
- Tuning knobs are exposed through `TerrainOptions` and documented in tests.
