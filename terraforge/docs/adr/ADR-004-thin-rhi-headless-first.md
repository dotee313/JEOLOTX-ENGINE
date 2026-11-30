# ADR-004: Thin RHI abstraction with a headless-first software backend

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

The eventual renderer targets Vulkan (primary), Metal, and D3D12 behind an RHI.
Milestone 0, however, must be verifiable in CI on three operating systems and
produce deterministic, inspectable output (a PNG of the generated world).

## Decision

Define a minimal `IRHI` interface with `present(const Framebuffer&)`. Implement
`SoftwareRHI` as a no-op that keeps the frame in memory, and an optional
`X11Window` backend compiled only when `TF_ENABLE_X11` is set and X11 is found.
All colour computation lives in `Framebuffer`/application code, not in the
backend. Vulkan/Metal/D3D12 backends will implement the same interface later.

## Consequences

- CI can render a world to PNG without a GPU or display server; screenshots
  become a regression artefact rather than a manual check.
- The optional X11 window gives a local interactive view at Milestone 0.
- `IRHI` is intentionally tiny; features such as lighting, particles, and
  2.5D projection are applied to the frame before `present()`.
- No engine monolith (bgfx/Unity/Unreal) is introduced.
