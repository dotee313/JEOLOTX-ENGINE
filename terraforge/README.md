# TerraForge Engine

**Milestone 0 — Foundation.** A new, independent god-simulation engine track
inside [JEOLOTX-ENGINE](../README.md). It does not replace or modify
`Age of Trade Winds` (still v0.4.0); it is a separate C++20 codebase with its own
build, CI, ADRs, and milestone sequence.

Target: terrain, politics, and borders that make a pixel-art god-game look like a
prototype. See the [project brief](#design-targets) and the
[ADR index](docs/adr/README.md) for the decisions behind the architecture.

## Quick start

```bash
# CMake presets (recommended)
cd terraforge
cmake --preset tf-headless          # or tf-debug / tf-release
cmake --build --preset tf-headless --parallel 4
ctest --preset tf-headless --output-on-failure
cmake --build --preset tf-headless --target tf_m0_preview
# -> build/tf-headless/terraforge_m0.png

# Plain CMake
cmake -S terraforge -B terraforge/build -DCMAKE_BUILD_TYPE=Release -DTF_ENABLE_X11=OFF
cmake --build terraforge/build -j
ctest --test-dir terraforge/build --output-on-failure
```

On Linux with `libx11-dev` installed, use `-DTF_ENABLE_X11=ON` (the default) to
also build the interactive window backend. Windows and macOS builds are headless.

## `tf_tile_view` options

| Option | Default | Meaning |
|---|---:|---|
| `--width N` | `256` | world width in tiles |
| `--height N` | `256` | world height in tiles |
| `--scale N` | `3` | framebuffer pixels per tile |
| `--seed N` | `1337` | generation seed (deterministic) |
| `--out FILE` | `terraforge_m0.png` | PNG output path (always written) |
| `--headless` | off | skip the X11 window loop |
| `--grid` | off | draw one-pixel tile grid lines |
| `--terrain classic\|full` | `full` | M0 generator vs M1 erosion/rivers/plates |
| `--rivers` / `--no-rivers` | on | show or hide river channels |
| `--plates` | off | tint tectonic plate boundaries |
| `--no-shading` | off | disable hillshade/AO for A/B comparison |

Example:

```bash
./build/tf-headless/tf_tile_view --width 256 --height 256 --scale 2 \
  --seed 1337 --headless --grid --out /tmp/terraforge.png
```

The tool prints world size, chunk count, framebuffer size, and seed.

## Current features (M0)

- C++20 header-only core: `Types`, `Tile`, `Chunk`, `World`, `Entity`/`EntityRegistry`.
- Chunked 64×64 world storage; default world 512×512 = 64 chunks.
- Deterministic four-octave fBm + ridged elevation with sea-level/moisture
  stretching, latitude-driven temperature, and **normalized continuous biome
  weights** (no one-hot tiles). All eight biomes occur in a default world.
- Dependency-free RGBA PNG writer, ARGB framebuffer, thin `IRHI`, software
  headless backend, optional X11 window.
- Standalone tests: determinism, bounds, weights, registry, chunk clamping.
- CI on Linux, Windows, and macOS with a generated PNG artefact.

## Design targets

| Subsystem | Milestone 0 state | Final target |
|---|---|---|
| Terrain | domain warp, 5-octave fBm, Voronoi plates, droplet erosion, D8 rivers, continuous biome weights | M1 delivered; later refinements (weathering, sediment types) |
| Rendering | height-derived hillshade/AO, day/night grading, animated rivers/foam, particles, bloom/vignette, isometric 2.5D | GPU backends and shader shadows remain future work |
| Settlements | settlement-level population, food, housing, sanitation, growth/famine, migration, physical trade routes, taxation | political control and war effects added in M4/M5 |
| Politics | families, offices, four governments, legitimacy, class/region satisfaction, revolutions, trust/fear/respect, casus belli, vassals | UI and war integration in M5/M6 |
| Borders | kingdom `control` field reserved; control-field module in M5 | control gradients, contested zones, border creep |
| Scripting | none | Lua or C# via Mono |
| GPU RHI | `IRHI` interface + software backend | Vulkan / Metal / D3D12 |

## Layout

```
terraforge/
├── CMakeLists.txt, CMakePresets.json
├── include/terraforge/core/     Types, Tile, Chunk, World, Entity
├── include/terraforge/render/   PngWriter, Framebuffer, RHI, SoftwareRHI, X11Window
├── src/                         SoftwareRHI.cpp, X11Window.cpp
├── apps/tile_view.cpp
├── tests/core_tests.cpp
├── docs/adr/                    Architecture Decision Records
└── MILESTONE.md                 accomplished / deferred per milestone
```

## Requirements

- C++20 compiler (GCC 11+, Clang 14+, MSVC 19.30+)
- CMake 3.21+
- Optional on Linux: X11 headers and `libx11-dev`
- No external libraries; no Gradle, no engine monolith

See [MILESTONE.md](MILESTONE.md) for what is done and what is deferred.
