# Codebase Refactoring — Repository, Subsystem and Shader Restructuring (R2–R4)

**Status**: Accepted

Second file of Part III of the [rendering roadmap](../roadmap.md).
[Module Boundaries](codebase-module-boundaries.md) holds the module-contract rationale, the
comparison protocol and R1; this file holds the milestones placed between M7 and scene documents:
**R2 → R3 → R4**. They add no rendering scope. Unless a section states otherwise they use the
[comparison protocol](codebase-module-boundaries.md#comparison-protocol) unchanged, and earlier
parity exceptions relax nothing here.

## R2 — RHI becomes RojoRHI

The RHI is the separately published, Apache-2.0 `rojo-rhi` repository, mounted at `RojoRHI/` as a
submodule with its own conventions, ADRs, conformance tests and CI. Luminex remains the primary
project and the RHI's required consumer; every RHI edit is a RojoRHI commit and reaches Luminex as
a pin bump ([ADR 0024](../decisions/0024-rhi-relocation-to-rojorhi.md)). This supersedes R1's
deferral of a standalone RHI and the earlier idea that waited for a second backend.

- **Identity.** Namespace `rojoRHI` and include root `rojoRHI/` (the one exception to lowercase
  naming, guarded by an include-spelling check), `ROJORHI_` macros, lowercase `rojorhi.` default
  labels, targets `RojoRHI` and `RojoRHIMetal4ImGui`. xmake in both repositories.
- **Order of work.** Rules first (conventions and founding ADRs before any source moves), then
  decouple in place so the component builds and tests as if alone while parent and candidate remain
  comparable, then one mechanical rename reproducible from a recorded substitution, then
  extraction with history, mounting and CI in both repositories. The public message callback is
  the only interface addition.
- **Deferred.** A second backend ([ADR 0007](../decisions/0007-d3d12-backend-target.md) governs it),
  releases or a package-registry entry, any RHI capability or semantic change, and unifying the two
  shader rules.

## R3 — Subsystems and tree restructure

Luminex has Donut's four subsystems (`Source/Core`, `Source/Engine`, `Source/Render`, `Source/App`)
over the `RojoRHI/` submodule, with Donut's dependency direction (Render depends on Engine, never
the reverse) and its division of responsibility: Core owns the math and data structures that carry
no domain meaning. Every tree has a second level matching its responsibilities, and no leaf folder
holds one file or more than about sixteen. Rendered output and shipped behavior do not change.

- **Scope.** R3 refactors code as well as moving it: header extractions, function relocations, a
  dependency reversal, target and namespace renames, extraction into Core, removal of duplicated
  implementations and decompositions by responsibility, each as its own commit under the
  comparison protocol. A unit that reaches its folder still mixing responsibilities has not met its
  slice. No pass label, shader basename, CLI option, schema, file format or existing test case name
  changes. Moves are one commit per destination folder, reproducible from a recorded path and
  include substitution, and `xmake format --check` passes at every commit because a recorded
  substitution lengthens paths and can push a line past the column budget unseen by policy or tests.
- **Seven slices, in order.** Documentation folders, shader folders, the Engine subsystem
  ([ADR 0025](../decisions/0025-engine-subsystem-and-render-on-engine.md)), Core and the catalog unit
  ([ADR 0026](../decisions/0026-core-charter-and-placement.md)), Render, App, then Tests with one
  architecture page per subsystem. Core precedes Render, App and Tests so each pushes generic code
  into a Core that already has a charter.
- **Shader folders.** `Shaders/Passes/<family>/` for each pass family, `Shaders/Common/` for modules
  imported by two or more families and `Shaders/Tests/` for oracles; an import checker enforces
  placement and locality.
- **Engine.** Scene description lives below the renderer. Asset stays a separately linked, CPU-only
  library inside `Engine/`, so tools and GPU-free builds link no Metal. The scene vocabulary leaves
  Render, `SceneView` stays Render's input contract and is built by a Render-side builder, and the
  checker rejects any Engine include of Render.
- **Core.** Domain-free math and data structures go to Core whatever their consumer count; each
  extraction is two commits, the Core type with its tests and then the call sites, and a duplicate
  is unified only where pinned output proves the contracts identical. Engine holds no authored
  content: the catalog becomes its own `Scenes` unit.
- **Render, App, Tests.** Render folders mirror the shader families; App keeps `Model/` and
  `Panels/` as checked layers because the checker proves by directory that the model reaches no
  ImGui, SDL or Metal; Tests mirror Source, with shared helpers in one `Support/` folder and tags,
  case names and run filters unchanged.
- **Deferred.** A repository-wide include directory or Donut's `include/` and `src/` split, headers
  shared between C++ and Slang, an engine-level shader factory or binding cache, a pass base class,
  moving the render graph out of Render, renaming Stage classes or test tags, Core vector types of
  its own, container wrappers, a VFS, a thread pool, platform or profiling layers, and everything
  the editor milestones own.

## R4 — Shader source deduplication

The scene shader variants share one implementation and differ only where the
[shader-style convention](../conventions/shader-style.md) says they must, while every compiled
pipeline stays separate. R4 ran after the shader folders existed and before M8 and G1 multiply the
mirrored edits the twin rule demands.

- **Scope.** The `ScenePass` family, four files that differ by exposure source and alpha coverage:
  thin entry-point files over one shared module with compile-time choices and no runtime branch,
  since the runtime-branch regression behind the twin files justifies separate pipelines but not
  whole-file duplication. The temporal resolve and upscale kernels are not merged for overlap
  alone; only a helper with one contract moves into a shared module.
- **Method.** A bounded experiment on a short-lived `exp/` branch compared generated MSL, reflected
  resource layout and rendered output with the parent under the strict parity matrix, ending in an
  adopt or DEFER decision. R4 changes generated shader source, so the identical-MSL gate does not
  apply; its own gates replace it.
- **Outcome.** DEFER. The twin files and the convention stay as they are
  ([ADR 0027](../decisions/0027-scene-pass-deduplication-defer.md), which also owns reopening).
- **Deferred.** Merging pipelines or adding a runtime exposure or coverage branch, any shading,
  binding or uniform-layout change, and other families.

## Opening a further R milestone

R5 is in [RojoRHI Interface Port](codebase-rojorhi-port.md); no identifier beyond R5 is reserved.
When a rendering slice would cross the checked layering or grow a unit past a review budget, the
owner opens the next R milestone with its own outcome and gates, not a wider allowlist.

## Milestones

- R2 · RHI becomes RojoRHI → https://github.com/AmanThuL/Luminex/issues/166
- R3 · Subsystems and tree restructure → https://github.com/AmanThuL/Luminex/issues/171
- R4 · Shader source deduplication → https://github.com/AmanThuL/Luminex/issues/179
