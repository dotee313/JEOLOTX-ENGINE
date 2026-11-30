# ADR-001: TerraForge as an isolated subproject inside JEOLOTX-ENGINE

- **Status:** Accepted
- **Date:** 2026-11-30
- **Decision makers:** engine architecture (autonomous per project brief)

## Context

The brief asks for a next-generation god-simulation engine, while the repository
already ships a working game (`Age of Trade Winds`, v0.4.0) with its own CMake
targets, Android build, and release history. The two codebases have different
language levels (C++20 vs C++17), build systems (CMake presets vs Makefile/CMake
+ aapt2), and release cadences. Rewriting or replacing the existing engine would
break a shipped game and contradict the "do not modify the previous game" rule.

## Decision

TerraForge lives under `terraforge/` with its own `CMakeLists.txt`,
`CMakePresets.json`, `include/`, `src/`, `apps/`, `tests/`, and `docs/`.
The root CMake target and the Android/JNI game are left untouched.
CI is scoped with a `paths:` filter to `terraforge/**` plus its workflow file.

## Consequences

- The existing game remains buildable and releasable exactly as before.
- TerraForge can adopt C++20, a different renderer stack, and an independent
  milestone/release sequence without compatibility pressure.
- Some utilities (PNG writing, noise) are reimplemented rather than shared,
  which is intentional: the two engines must not become coupled.
- Contributors must select the subproject explicitly (`cmake -S terraforge ...`).
