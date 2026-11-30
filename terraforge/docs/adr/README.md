# Architecture Decision Records (TerraForge)

| ADR | Title | Status |
|---|---|---|
| [001](ADR-001-subproject-layout.md) | TerraForge as an isolated subproject inside JEOLOTX-ENGINE | Accepted |
| [002](ADR-002-header-only-core.md) | Header-only, dependency-free C++20 simulation core | Accepted |
| [003](ADR-003-chunked-world.md) | 64×64 chunked world with per-chunk simulation ownership | Accepted |
| [004](ADR-004-thin-rhi-headless-first.md) | Thin RHI abstraction with a headless-first software backend | Accepted |
| [005](ADR-005-continuous-biome-weights.md) | Continuous biome weight vectors stored on every tile | Accepted |
| [006](ADR-006-deterministic-noise.md) | Deterministic integer-hash noise with ridged fBm | Accepted |

Every non-trivial architectural decision added in later milestones must be
recorded here before the corresponding commit.
