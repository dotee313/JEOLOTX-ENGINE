# TerraForge Engine

**Milestone 6 — playable vertical slice delivered.** TerraForge is an independent
god-simulation engine track inside [JEOLOTX-ENGINE](../README.md). It does not
replace or modify `Age of Trade Winds` (still v0.4.0); it is a separate C++20
codebase with its own build, CI, ADRs, and milestone sequence.

Target: terrain, politics, and borders that surpass a pixel-art WorldBox-style
prototype. See the [project brief](#design-targets) and the
[ADR index](docs/adr/README.md) for the decisions behind the architecture.

## Quick start

```bash
cd terraforge
cmake --preset tf-headless          # or tf-debug / tf-release
cmake --build --preset tf-headless --parallel 4
ctest --preset tf-headless --output-on-failure

cmake --build --preset tf-headless --target tf_m0_preview  # classic terrain
cmake --build --preset tf-headless --target tf_m1_preview  # erosion + rivers
cmake --build --preset tf-headless --target tf_m2_preview  # dawn/noon/dusk/night + 2.5D
cmake --build --preset tf-headless --target tf_m6_preview  # scripted slice
# PNGs land in build/tf-headless/terraforge_*.png
```

Plain CMake also works:

```bash
cmake -S terraforge -B terraforge/build -DCMAKE_BUILD_TYPE=Release -DTF_ENABLE_X11=OFF
cmake --build terraforge/build -j
ctest --test-dir terraforge/build --output-on-failure
```

On Linux with `libx11-dev`, `-DTF_ENABLE_X11=ON` (the default in plain CMake)
builds the interactive window backend. Windows and macOS are headless.

## Applications

### `tf_tile_view` — terrain/elevation preview

| Option | Default | Meaning |
|---|---:|---|
| `--width N` / `--height N` | `256` | world size in tiles |
| `--scale N` | `3` | framebuffer pixels per tile |
| `--seed N` | `1337` | deterministic generation seed |
| `--out FILE` | `terraforge_m0.png` | PNG output path |
| `--headless` | off | skip the X11 window loop |
| `--grid` | off | one-pixel tile grid lines |
| `--terrain classic\|full` | `full` | M0 generator vs M1 erosion/rivers/plates |
| `--rivers` / `--no-rivers` | on | show or hide river channels |
| `--plates` | off | tint tectonic plate boundaries |
| `--no-shading` | off | disable hillshade/AO for A/B comparison |
| `--time F` | `0.25` | sun/animation phase 0..1 |
| `--no-postfx` | off | disable grade, vignette and bloom |
| `--particles` | off | draw particles/HUD in 2.5D |
| `--25d` | off | isometric 2.5D projection |

### `tf_visual` — lighting/water/particle gallery

```bash
./build/tf-headless/tf_visual --headless --out-prefix /tmp/tf_m2_ --scale 1
# writes tf_m2_dawn.png, _noon.png, _dusk.png, _night.png, _iso25d.png
```

With X11 enabled and no `--headless`, it cycles phases at ~15 FPS.

### `tf_god_sim` — playable slice

```bash
./build/tf-headless/tf_god_sim --headless --width 128 --height 128 \
  --scale 2 --seed 1337 --out /tmp/slice.png --report /tmp/slice.txt \
  --commands 'status;step 200;war 1 2;step 200;revolution 3;save s.txt;load s.txt'
```

| Option | Default | Meaning |
|---|---:|---|
| `--seed N` | `1337` | world/generation seed |
| `--width N` / `--height N` | `256` | world size (rounded to chunks) |
| `--scale N` | `2` | pixels per tile |
| `--kingdoms N` | `4` | number of realms |
| `--speed N` | `1` | ticks per step (1..16) |
| `--ticks N` | `0` | deterministic headless steps |
| `--script FILE` / `--commands TEXT` | — | replay commands (`;` or newline separated) |
| `--time F` | `0.35` | initial sun phase |
| `--out FILE` | `terraforge_slice.png` | PNG snapshot |
| `--report FILE` | `terraforge_slice_report.txt` | text state report |
| `--25d`, `--particles`, `--headless` | off | presentation flags |

Commands: `status`, `pause`, `resume`, `speed N`, `step N` (app-level),
`war A B`, `peace A B`, `revolution A`, `inspect X Y`, `train OWNER KIND X Y`,
`move ARMY X Y`, `build X Y`, `time F`, `mode 2d|25d`, `camera X Y`,
`save PATH`, `load PATH`, `new SEED W H`. The X11 window maps keys:
Space pause, `+`/`-` speed, `w`/`p` war/peace, `r` revolution, `v` 2.5D,
`i` inspect, `s`/`l` save/load, arrows pan, `q` quit.

## Current features (M0–M6)

- C++20 header-only core: `Types`, `Tile`, `Chunk`, `World`, `Entity`/`EntityRegistry`;
  64×64 chunked storage and deterministic seeded generation.
- Terrain: domain-warped 5-octave fBm, ridged multifractal, jittered Voronoi
  plates with continuous ranges/rifts, droplet hydraulic erosion with sediment
  transport, D8 flow accumulation, lakes and carved rivers; eight normalized
  continuous biome weights with all biomes present in a default world.
- Rendering: continuous biome blending, height-derived hillshade/AO, forest
  canopy density, snowlines, wet coasts, foam rivers, animated water, dawn/dusk
  warm and night cool grading, bloom/vignette, deterministic particles, tiny
  HUD font and a height-aware isometric 2.5D mode; software framebuffer,
  dependency-free PNG writer, thin `IRHI`, optional X11 backend.
- Settlements: per-settlement population/food/housing/sanitation/defence/wealth,
  tile-derived production, taxation, famine, disease, migration, physical trade
  routes with disruption flags.
- Politics: families/offices/grievances, monarchy/republic/junta/theocracy,
  legitimacy and succession, class- and region-specific satisfaction,
  condition-driven revolutions with ideological contagion, separate
  trust/fear/respect, casus belli, coalitions and vassal tribute.
- Borders/war: per-kingdom continuous control fields with radiate/decay/cultural
  creep, contested and lawless detection, four unit kinds with terrain
  modifiers, supply/morale, deterministic pathing/combat, gradient border
  rendering with pulsing contested zones.
- Runtime: scripted headless vertical slice and optional X11 play mode,
  versioned text save/load (`TFV1`), distance-based chunk LOD scheduler, CI
  artefacts on Linux/Windows/macOS.

## Verification snapshot

- `ctest`: **10/10 passed** (core 56, terrain 25, visual 39, visual integration
  13, settlement 47, politics 70, border 50, LOD 70, save 22, god-game checks).
- 256×256 full terrain generation: **~252 ms** at `-O2`; all eight biomes.
- 2048×2048 slice: generation+init **27.1 s** (one-off), 200 ticks **83 ms**
  (**0.42 ms/tick** with LOD), 4096×4096 frame render **3.35 s**.
- PNG previews: classic M0, eroded M1 with rivers, four day phases, 2.5D, and
  the scripted M6 slice with save/load and a revolution trigger.
- X11 build compiles and passes the same 10 tests; root `make test` is unchanged.

## Design targets

| Subsystem | Delivered | Deferred |
|---|---|---|
| Terrain | domain warp, plates, erosion, D8 rivers, continuous biomes | weathering/sediment classes |
| Rendering | software lighting, water, particles, post FX, 2.5D | Vulkan/Metal/D3D12, shader shadows |
| Settlements | population, migration, production, trade, taxation | political route blocking wired into UI |
| Politics | families, governments, legitimacy, revolution, diplomacy | scripting (Lua/C#) |
| Borders | control gradients, contested zones, armies and war | sparse chunk-backed control for huge maps |
| Runtime | headless script + X11 play, saves, LOD | mobile packaging, GPU backends |

## Layout

```
terraforge/
├── CMakeLists.txt, CMakePresets.json
├── include/terraforge/core/     Types, Tile, Chunk, World, Entity
├── include/terraforge/terrain/  Noise, Tectonics, Erosion, Hydrology, TerrainGenerator
├── include/terraforge/render/   Framebuffer, PngWriter, RHI, SoftwareRHI, X11Window,
│                                TileRenderer, Lighting, WaterAnimation, Particles,
│                                PostFX, IsoProjector, BitmapFont, BorderRenderer
├── include/terraforge/sim/      Rng, Settlement, Economy, SettlementSim, Army,
│                                WarSim, SimScheduler, SaveGame, GodGame
├── include/terraforge/pol/      Ideology, Faction, Kingdom, Satisfaction,
│                                Diplomacy, PoliticsSim, Control
├── src/                         SoftwareRHI.cpp, X11Window.cpp
├── apps/                        tile_view.cpp, tf_visual.cpp, tf_god_sim.cpp
├── tests/                       10 standalone test binaries
├── docs/adr/                    ADR-001..016
└── MILESTONE.md                 accomplished / deferred per milestone
```

## Requirements

- C++20 compiler (GCC 11+, Clang 14+, MSVC 19.30+)
- CMake 3.21+
- Optional on Linux: X11 headers and `libx11-dev`
- No external libraries; no Gradle, no engine monolith

See [MILESTONE.md](MILESTONE.md) for per-milestone detail and
[docs/adr/](docs/adr/README.md) for architecture decisions.
