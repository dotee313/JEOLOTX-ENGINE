# MILESTONE 0 — Foundation

**Status:** complete and verified locally. CI runs the same build/tests/render on
Linux (with X11), Windows, and macOS after each push.

## Delivered

- **Repository & build**
  - Isolated subproject `terraforge/`; the existing `Age of Trade Winds` targets are unchanged.
  - `CMakeLists.txt` with `tf_core` (INTERFACE), `tf_render` (STATIC), `tf_tile_view`, `tf_core_tests`, and the `tf_m0_preview` target.
  - `CMakePresets.json`: `tf-debug`, `tf-release`, `tf-headless`.
  - `.gitignore` and CI workflow `.github/workflows/terraforge-ci.yml` for Linux, Windows, and macOS.
- **Core data model** (`include/terraforge/core/`)
  - `Types.hpp` — fixed-width aliases, `TILE_SIZE = 1`, `CHUNK_SIZE = 64`, `Vec2i`.
  - `Tile.hpp` — elevation, moisture, temperature, continuous biome weights, terrain, resources, infrastructure, owner, control, cultural influence.
  - `Chunk.hpp` — 64×64 tile array with bounds-safe `at(lx, ly)`.
  - `World.hpp` — chunked world, rounded dimensions, `chunkAt`, `tileAt`, deterministic `generate(seed)` with 4-octave fBm + ridged noise, sea-level/moisture stretching so all eight biomes occur in one world.
  - `Entity.hpp` — `Entity` and `EntityRegistry` with stable IDs.
- **Render / window** (`include/terraforge/render/`, `src/`)
  - `PngWriter.hpp` — dependency-free RGBA PNG encoder (stored zlib blocks, CRC32, Adler-32).
  - `Framebuffer.hpp` — ARGB framebuffer with `clear`, `set`, `rect`, `writePng`.
  - `RHI.hpp` + `SoftwareRHI` — headless presentation interface and no-op backend.
  - `X11Window` — optional Linux window backend behind `TF_ENABLE_X11`.
  - `apps/tile_view.cpp` — CLI that generates a world and renders it headlessly or in an X11 window.
- **Tests** (`tests/core_tests.cpp`) — standalone C++20 checks for chunk count, bounds, determinism, biome weights, biome variety (all eight dominate somewhere), entity registry, and chunk clamping. **56 PASS lines, 0 failures.**
- **Documentation** — six ADRs in `docs/adr/`, this milestone summary, and a subproject README.

## Verification

```bash
cd terraforge
cmake --preset tf-headless
cmake --build --preset tf-headless --parallel 4
ctest --preset tf-headless --output-on-failure
cmake --build --preset tf-headless --target tf_m0_preview
```

Direct compiler checks used during development:

```bash
g++ -std=c++20 -O2 -I terraforge/include terraforge/tests/core_tests.cpp -o /tmp/tf_core_tests && /tmp/tf_core_tests
g++ -std=c++20 -O2 -I terraforge/include terraforge/apps/tile_view.cpp terraforge/src/SoftwareRHI.cpp -o /tmp/tf_tile_view
/tmp/tf_tile_view --width 128 --height 128 --scale 2 --seed 1337 --headless --grid --out /tmp/tf_m0.png
```

### Local results (2026-11-30)

- `ctest --preset tf-headless`: **1/1 passed**; `tf_core_tests` prints **56 PASS** lines and exits 0.
- `tf_m0_preview`: 128×128 tiles → 4 chunks → 384×384 PNG, seed 1337.
  PNG is RGBA colour type 6, decodes correctly, 3,015 distinct colours.
- Linux X11 configuration (`-DTF_ENABLE_X11=ON`) configures, compiles, links,
  and passes the same tests.
- Existing engine regression: root `make test` → `OK: provinces=215 states=29
  countries=10 gdp=1520 routes=35` (Age of Trade Winds untouched).
- Biome distribution for seed 1337 over 256×256 tiles: ocean 13.8%, beach 8.0%,
  grass 52.1%, forest 3.6%, desert 4.0%, mountain 5.1%, snow 7.7%, wetland 5.7%.

The same build, tests, and render are reproduced by GitHub Actions on every push.

## Deferred to later milestones

- **M1:** domain warping, hydraulic erosion, flow-accumulated rivers, plate boundaries, biome blending in the renderer.
- **M2:** directional lighting, normals from height, canopy shadows, water animation, particles, post-processing, 2.5D mode.
- **M3:** settlements, population, demographics, migration, production/trade/taxation.
- **M4:** families, governments, legitimacy, per-class satisfaction, revolutions, diplomacy (trust/fear/respect), vassals.
- **M5:** control-strength fields, gradient/contested border rendering, armies and war.
- **M6:** UI, save/load, chunk streaming, simulation LOD, performance polish, final vertical slice.

Explicitly out of scope for M0: GPU backends (Vulkan/Metal/D3D12), Lua/C# scripting, erosion, politics, borders, and mobile packaging.

---

# MILESTONE 1 — Terrain Generation

**Status:** complete and verified locally.

## Delivered

- `terrain/Noise.hpp` — deterministic integer-hash value noise, 5-octave fBm,
  ridged multifractal, and domain warping.
- `terrain/Tectonics.hpp` — jittered Voronoi plates, boundary detection, ridge
  uplift and rift lowering so ranges are continuous.
- `terrain/Erosion.hpp` — droplet hydraulic erosion with sediment transport and
  deposition, seeded per chunk.
- `terrain/Hydrology.hpp` — D8 flow accumulation, sink lakes, log-normalized
  `Tile::flow`, carved river channels (`Tile::river`), and above-threshold
  river flags.
- `terrain/TerrainGenerator.hpp` — composable generation pipeline with
  `TerrainOptions` flags, continuous biome weights, and all eight biomes.
- `render/TileRenderer.hpp` — continuous biome blending, hillshade from
  elevation gradients, forest canopy density, snowlines, wet coastlines, and
  foam-highlighted rivers; optional plate tinting and A/B shading toggle.
- `apps/tile_view.cpp` — `--terrain classic|full`, `--rivers/--no-rivers`,
  `--plates`, `--no-shading`, plus the original flags and both PNG/X11 paths.
- `tests/terrain_tests.cpp` — determinism, erosion delta, downhill rivers, plate
  variety, biome normalization/variety, and a generation timing report.
- ADR-007 (erosion) and ADR-008 (flow routing and plates).

## Deferred to later milestones

- **M2:** dynamic lighting/particles/water animation/post FX and 2.5D mode.
- **M3+:** settlements, politics, borders, war, UI, save/load, streaming.

Explicitly out of scope for M1: GPU backends, scripting, gameplay systems.

### Local results (M1)

- `ctest`: 4/4 passed (`core_tests` 56 PASS, `terrain_tests` 25 PASS,
  `visual_tests` 39 PASS, `sim_tests` 47 PASS — the latter two are M2/M3 modules
  compiled ahead of their integration commits).
- Full generation of 256×256 with domain warp + plates + erosion + rivers:
  **252 ms** at -O2; 15,678 tiles changed by erosion, 892 river channel tiles,
  60 sink lakes, 4 plate ids.
- Determinism: seed 4242 hash `6874539149799859003`, seed 4243 hash
  `9179791694621018254`, repeated generation identical.
- `tf_m1_preview`: 256×256 tiles → 16 chunks → 512×512 RGBA PNG, 4,024 river
  tiles; `tf_m0_preview` still renders the classic generator for regression.
- All eight biomes present; weights normalized; classic M0 tests unchanged.

---

# MILESTONE 2 — Visual Fidelity

**Status:** modules complete; renderer integration in progress.

## Delivered

- `render/Lighting.hpp` — sun-altitude/azimuth hillshade from height gradients,
  baked AO in valleys, dawn/dusk warm tint, cool night tint.
- `render/WaterAnimation.hpp` — flow- and time-driven river highlights and
  shoreline foam.
- `render/Particles.hpp` — deterministic smoke/dust/spark/rain/snow records
  with fixed-step update and a 4096-particle cap.
- `render/PostFX.hpp` — colour grading, radial vignette, 3×3 bright-pass bloom.
- `render/IsoProjector.hpp` — height-aware isometric projection for 2.5D.
- `render/BitmapFont.hpp` — tiny 3×5 deterministic HUD font.
- `tests/visual_tests.cpp` — 39 PASS checks for all modules.
- ADR-009 (lighting) and ADR-010 (particles / 2.5D).

## Deferred to later milestones

- GPU backends (Vulkan/Metal/D3D12), shader-based lighting, full shadow maps.
- M6 adds the interactive HUD and animated presentation of these systems.

---

# MILESTONE 3 — Settlements & Population

**Status:** complete and verified locally.

## Delivered

- `sim/Rng.hpp` — seeded splitmix64, no global randomness.
- `sim/Settlement.hpp` — per-settlement population, food, housing, sanitation,
  defence, wealth, per-resource stock and satisfaction.
- `sim/Economy.hpp` — tile/weight-derived production, taxation and revenue.
- `sim/SettlementSim.hpp` — 20 Hz fixed-step growth, famine, disease, refugee
  migration, physical trade routes with blockage, and deterministic state.
- `tests/sim_tests.cpp` — 47 PASS checks including identical-state determinism.
- ADR-011 (population ownership) and ADR-012 (physical trade routes).

## Deferred to later milestones

- M4 adds families/governments that set tax rates and offices.
- M5 adds control fields that determine route blockage during war.
- M6 adds save/load and UI for settlements and routes.

---

# MILESTONE 4 — Politics & Factions

**Status:** complete and verified locally.

## Delivered

- `pol/Ideology.hpp`, `pol/Faction.hpp` — dynasties with wealth, prestige,
  three-axis ideology, offices and concrete grievances.
- `pol/Kingdom.hpp` — monarchy/republic/junta/theocracy with distinct
  legitimacy sources, succession weakness, coups, heresy and vassalage.
- `pol/Satisfaction.hpp` — multi-factor, class- and region-specific
  satisfaction with class-specific rebellion thresholds.
- `pol/Diplomacy.hpp` — separate trust/fear/respect, casus belli events,
  legitimacy cost for unjust wars, coalition risk and peace.
- `pol/PoliticsSim.hpp` — seeded fixed-step orchestration; revolutions emerge
  from conditions and spread by ideological/grievance similarity.
- `tests/politics_tests.cpp` — 70 PASS checks, including a monarchy collapsing
  from famine + high tax + weak heir with no external attack.
- ADR-011 and ADR-012 cover the population/trade foundations used here.

## Deferred to later milestones

- M5 connects kingdom wealth/legitimacy to control fields and warfare.
- M6 exposes policies, coups and diplomacy through the playable UI and saves.

---

# MILESTONE 5 — Borders & War

**Status:** complete and verified locally.

## Delivered

- `pol/Control.hpp` — per-kingdom control fields that radiate from population
  centres, project from armies, decay without maintenance and creep culturally;
  contested and lawless-frontier detection.
- `sim/Army.hpp` / `sim/WarSim.hpp` — infantry/archer/cavalry/ship with terrain
  modifiers, supply, morale, deterministic pathing and combat resolution.
- `render/BorderRenderer.hpp` — gradient blending by control strength,
  desaturated lawless zones and pulsing contested tiles.
- `tests/border_tests.cpp` — 50 PASS checks including downhill-free control
  radiate/decay, infantry advantage in mountains, cavalry on plains, and
  deterministic combat over 200 ticks.
- ADR-003 and ADR-014 define the chunk/control architecture used here.

## Deferred to later milestones

- M6 wires control and war into the playable runtime, UI and save file.

---

# MILESTONE 6 — Vertical Slice Polish

**Status:** complete and verified locally.

## Delivered so far

- `sim/SimScheduler.hpp` — Chebyshev-distance LOD over chunks (periods
  1/4/16/64), player-attention override for 256 updates, deterministic camera
  traces; `tests/lod_tests.cpp` with 70 PASS checks.
- ADR-013 (versioned saves), ADR-014 (LOD) and ADR-015 (playable runtime).

## Completed integration

- `sim/SaveGame.hpp` — versioned `TFV1` text format with atomic writes, unknown
  section skipping and exact f32 round-trips for world/settlements/politics/
  control/armies/tick/sun; `tests/save_tests.cpp` passes all checks.
- `sim/GodGame.hpp` — one owner of all layers, deterministic command interface,
  LOD-driven ticking, ownership refresh, HUD render and report generation.
- `apps/tf_god_sim.cpp` — headless scripted replay and optional X11 play mode
  (pause/speed, camera, inspect, train/move, build, war/peace, revolution,
  2.5D, save/load); `tests/god_tests.cpp` verifies determinism and commands.
- ADR-013..016 and the full README/MILESTONE documentation set.

### Local results (M6)

- Full `ctest`: **10/10 passed** with 442 individual PASS assertions in total.
- `tf_m6_preview`: 128×128 slice, 1200 scripted ticks, 256×256 RGBA PNG and
  text report; war, peace and a condition-driven revolution are exercised.
- Scripted save→load round-trip preserves the rebellion state and tick.
- Performance at 2048×2048: generation+initialisation 27.1 s (one-off),
  200 simulation ticks 83 ms (0.42 ms/tick with LOD), 4096×4096 render 3.35 s;
  peak RSS 462 MB.
- Linux X11 build: all 10 tests pass and all four preview targets generate PNGs.

### Local results (M2)

- `ctest -R 'tf_(core|terrain|visual|visual_integration)_tests'`: 4/4 passed;
  `visual_tests` 39 PASS, `visual_integration_tests` 13 PASS.
- `tf_m2_preview` wrote five PNGs: dawn/noon/dusk/night (128×128) and a
  1049×570 isometric frame. Mean brightness: noon 106.7, dawn 20.1, dusk 20.5,
  night 14.8 — day/night grading is visibly distinct.
- Repeated renders with the same seed and time are byte-identical; 25D output
  uses a different framebuffer size from the top-down view.
