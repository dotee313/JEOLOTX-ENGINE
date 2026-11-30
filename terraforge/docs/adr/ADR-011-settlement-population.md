# ADR-011: Population belongs to settlements, not tiles

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M3

## Context

WorldBox-style per-tile population cannot express housing, sanitation, class
satisfaction, or refugees moving across a world. The brief explicitly requires
settlement-level demographics and migration.

## Decision

`Settlement` owns population, food, housing, sanitation, defence, wealth, and
per-resource stock. `SettlementSim` advances them at the engine's fixed 20 Hz
tick (20 ticks = one simulated day). Production is derived from surrounding
tiles and biome weights; migration moves population between settlements toward
safety and opportunity. `Rng` is a seeded splitmix64 generator owned by the sim.

## Consequences

- Famine, disease, war losses, and refugee flows are emergent from local state
  rather than scripted events.
- Tiles remain physical geography; political ownership and control are layered
  on top in later milestones without changing population storage.
- Determinism is preserved by seeding all variation from `SettlementSim`.
- Save format v1 can serialize settlements independently of world tiles.
