# ADR-016: Continuous control fields instead of binary ownership

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M5

## Context

A hard `owner` integer per tile cannot represent contested provinces, hollow
frontiers, cultural drift, or the gradual collapse of a state. WorldBox-style
binary painting makes every border snap instantly and cannot show the front
line moving under army pressure.

## Decision

`ControlField` stores one float per kingdom per tile. Population centres radiate
control with distance decay, armies project local control, unmaintained control
decays, and cultural creep propagates from dominant neighbours. `dominant()`
derives tile ownership above a threshold; two kingdoms above another threshold
mark the tile contested, and tiles below all thresholds are lawless frontier.
`BorderRenderer` blends these strengths into gradients and pulses contested
zones.

## Consequences

- Borders move continuously as a consequence of settlement wealth, migration
  and military presence; they are not painted by a separate script.
- War acts on the same field as economics, so cutting a trade route or occupying
  a river mouth has immediate visual and political effects.
- Memory cost is `kingdoms × tiles × 4 bytes`; acceptable for the 2048² target
  (16 kingdoms ⇒ 256 MB), with sparse chunk-backed storage deferred.
- Deterministic decay and creep allow save/load and LOD scheduling without
  hidden state.
