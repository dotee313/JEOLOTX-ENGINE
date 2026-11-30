# ADR-012: Trade routes are physical paths with disruption

- **Status:** Accepted
- **Date:** 2026-11-30
- **Milestone:** M3

## Context

The brief rejects a single abstract "economy score": trade must have geography,
so controlling a mountain pass or river mouth should matter. Blocking a route
must be an act of war later.

## Decision

`TradeRoute` stores two settlement ids, Euclidean distance, accumulated wealth,
and a `blocked` flag. Wealth transfer per tick is proportional to endpoint
production and inverse distance. Routes follow the map functionally: terrain
and later military control can mark them blocked. Taxation and satisfaction are
computed locally in `Economy`.

## Consequences

- Banditry and war can be represented by toggling `blocked`, giving immediate
  economic consequences.
- Route geometry enables a later road/wall infrastructure layer on tiles.
- Physical distance discourages unrealistic long-range wealth flows.
- Trade state is deterministic and serialisable with settlements.
