# ADR-013: Versioned text save format for the whole world state

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M6

## Context

A vertical slice must be resumable. World tiles, settlements, factions,
diplomacy, control fields, armies, and simulation time all need to survive a
restart, and future milestones will change the schemas.

## Decision

`SaveLoad.hpp` writes a versioned text format (`TFV1` header, `key value` lines,
length-prefixed strings) containing: seed, generation options, tile arrays,
settlements, routes, factions/kingdoms, diplomacy relations, control fields,
armies, simulation tick, and sun phase. Unknown future sections are skipped by
key rather than by byte offset. Writes are atomic (temp file then rename).

## Consequences

- Saves are human-inspectable and diffable in CI.
- Adding a field in a later milestone does not invalidate older saves as long
  as readers default missing keys.
- Text saves are larger than binary; acceptable for the vertical slice, with a
  binary chunk format deferred.
- Determinism is preserved: loading a save and ticking yields identical state.
