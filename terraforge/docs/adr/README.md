# Architecture Decision Records (TerraForge)

| ADR | Title | Status |
|---|---|---|
| [001](ADR-001-subproject-layout.md) | TerraForge as an isolated subproject inside JEOLOTX-ENGINE | Accepted |
| [002](ADR-002-header-only-core.md) | Header-only, dependency-free C++20 simulation core | Accepted |
| [003](ADR-003-chunked-world.md) | 64×64 chunked world with per-chunk simulation ownership | Accepted |
| [004](ADR-004-thin-rhi-headless-first.md) | Thin RHI abstraction with a headless-first software backend | Accepted |
| [005](ADR-005-continuous-biome-weights.md) | Continuous biome weight vectors stored on every tile | Accepted |
| [006](ADR-006-deterministic-noise.md) | Deterministic integer-hash noise with ridged fBm | Accepted |
| [007](ADR-007-hydraulic-erosion.md) | Droplet hydraulic erosion as a mandatory generation pass | Accepted |
| [008](ADR-008-flow-routing.md) | D8 flow accumulation, Voronoi plates and river channels | Accepted |
| [009](ADR-009-lighting-pipeline.md) | Height-derived normals and time-of-day lighting in software | Accepted |
| [010](ADR-010-particles-and-25d.md) | Data-driven particles and a projection-only 2.5D mode | Accepted |
| [011](ADR-011-settlement-population.md) | Population belongs to settlements, not tiles | Accepted |
| [012](ADR-012-physical-trade.md) | Trade routes are physical paths with disruption | Accepted |
| [013](ADR-013-versioned-save.md) | Versioned text save format for the whole world state | Accepted |
| [014](ADR-014-lod-streaming.md) | Distance-based simulation LOD over chunks | Accepted |
| [015](ADR-015-vertical-slice-runtime.md) | Playable vertical slice as a headless-first desktop app | Accepted |
| [016](ADR-016-control-fields.md) | Continuous control fields instead of binary ownership | Accepted |

Every non-trivial architectural decision added in later milestones must be
recorded here before the corresponding commit.
