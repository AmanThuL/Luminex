# Codebase Refactoring — RojoRHI Interface Port (R5)

**Status**: Accepted

Third file of Part III of the [rendering roadmap](../roadmap.md).
[Module Boundaries](codebase-module-boundaries.md) holds the module-contract rationale, the
comparison protocol and R1; [Repository, Subsystem and Shader Restructuring](codebase-restructuring.md)
holds R2 to R4. This file holds R5. It adds no rendering scope.

## R5 — Luminex runs on the RojoRHI v2 interface

Luminex `main` builds and runs only on RojoRHI's v2 interface (`RojoRHI` and `RojoRHIImGui`). The
editor with detached windows, headless `--screenshot`, `--capture-sequence` and `--measure`, GPU
capture and every rendered feature work as they did on v1, and RojoRHI is free to delete v1.
RojoRHI gains only what the port shows it needs, each addition merged in RojoRHI first.

- **Order of work.** First a bump to RojoRHI's legacy targets, then Luminex-owned seams that absorb
  what v2 does differently (error type, GPU context, readback, capture schema, a lowered frame
  description either interface can emit) while still on v1 and changing no pixel, then the
  interface switch and stage ports on an integration branch that reaches `main` as one squash
  commit, then the pin of the release that deletes v1, then profile-led optimization as separate
  pull requests. `main` takes no work outside R5 until the integration branch lands.
- **Parity gate.** Against a frozen v1 build: tests at ledger-adjusted counts, images within the
  `strict` and vendor profiles with byte identity reported per case, long smokes with no
  validation message, and paired costs not slower beyond noise.
  [ADR 0033](../decisions/0033-rojorhi-conformance-replaces-checkpoint-a.md) replaces the old
  conformance checkpoint with RojoRHI's own conformance suite.
- **Optimization rule.** The v2 frame is measured against the frozen v1 build and made cheaper only
  where paired evidence allows, with no cost regression.
- **Deferred.** Luminex on D3D12, new rendering features, scene-pass deduplication
  ([ADR 0027](../decisions/0027-scene-pass-deduplication-defer.md) owns it), mesh shaders, async
  compute and a pipeline cache before parity, and re-baselining historical evidence.

## Milestones

- R5 · Luminex runs on the RojoRHI v2 interface → https://github.com/AmanThuL/Luminex/issues/129
