# ADR-005: Continuous biome weight vectors stored on every tile

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

The brief explicitly rejects hard biome tiles: coastlines and forests must blend
over several tiles. Retrofitting weights later would require a save-format break
and would force every renderer/simulation change to be made twice.

## Decision

`Tile` carries `std::array<f32, static_cast<u8>(Biome::COUNT)> weights`,
normalized to sum to 1, alongside a single `terrain` byte holding the dominant
biome for fast simulation paths. Generation writes smooth mixed weights; a pure
one-hot vector is only allowed where a biome genuinely dominates.

## Consequences

- Renderers interpolate colour, vegetation density, and texture from weights;
  simulation may use the dominant biome with blended modifiers.
- Memory per tile increases (8 floats ≈ 32 bytes), which is accepted and tracked
  in ADR-003's chunk memory note.
- Tests assert normalization and the presence of mixed vectors, so regressions
  to hard tiles fail the build.
- The save format must store weights at full precision for determinism.
