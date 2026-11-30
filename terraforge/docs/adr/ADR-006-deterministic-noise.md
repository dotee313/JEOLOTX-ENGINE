# ADR-006: Deterministic integer-hash noise with ridged fBm, no noise library

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Terrain fidelity is the core differentiator, and replayability plus deterministic
tests require bit-identical results for the same seed across CI platforms.
External noise libraries vary in floating-point behaviour and add dependencies.

## Decision

`World::generate(seed)` uses an internal integer hash as the lattice source for
value noise, four fBm octaves for continental shapes, and a ridged component for
mountain spines. Moisture and temperature are derived from elevation, latitude,
and additional noise. The implementation is header-only and uses only `std`.

## Consequences

- Same seed ⇒ identical tile hashes on Linux, Windows, and macOS.
- Different seeds ⇒ measurably different hashes (tested).
- Value noise is a deliberate Milestone 0 baseline; domain warping, hydraulic
  erosion, flow accumulation, and plate boundaries replace/extend it in
  Milestone 1 without changing the public API.
- All randomness flows from `seed`; no `rand()` or wall-clock input is used.
