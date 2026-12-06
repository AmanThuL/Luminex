# Rendering Roadmap

**Status**: Accepted

This page and its track pages own Luminex's direction, ordering principles and cross-track
dependencies. Milestone state, gates and evidence live on the public
[Luminex Roadmap board](https://github.com/users/AmanThuL/projects/2) and in each milestone's
issue. Nothing in `docs/` records state.

## Direction

Luminex is a Metal 4-first modern rendering playground and portfolio: visible image quality and
verifiable graphics engineering are both outcomes. The
[founding design](decisions/0000-founding-design.md) and the
[research synthesis](research/2026-08-09-rendering-pipeline-synthesis.md) set the target: a
graph-scheduled, GPU-driven hybrid renderer whose raster, screen-space, ray, reconstruction and
cache paths share scene, material, light and temporal semantics. The RHI grows through real
consumers, and it now lives in its own repository as RojoRHI.

[ADR 0007](decisions/0007-d3d12-backend-target.md) governs production backends: D3D12 second, when a
validated host exists; Vulkan is research only. A benchmark adapter is not a production backend, and
extra hardware is not a renderer gate. The hardware floor is the Metal 4 baseline. Mesh shaders and
ray tracing run on every Metal 4 device; Apple M3/A17 Pro or later adds their hardware
acceleration, and M5/A19 Pro or later adds neural acceleration. CUDA is a training substrate, never
a backend. The [2026-09-14 direction review](research/2026-09-14-rendering-direction-review.md) and
the [geometry direction review](research/2026-10-01-geometry-direction-review.md) record the
evidence behind the current order. The earlier
[graphics paradigm fit assessment](research/2026-09-06-graphics-paradigm-project-fit.md) opened
neural research without requiring M8 to M11. [Architecture](architecture/overview.md) and the
[frame walkthrough](architecture/frame-pipeline.md) describe what exists today; this roadmap
describes boundaries, not capabilities.

## Tracks

Each track page owns the boundaries, technique direction and deferrals of its milestones. Every
milestone has one epic issue, listed on its track page.

**Foundations** ([page](roadmap/rendering-foundations.md); epics
[M1](https://github.com/AmanThuL/Luminex/issues/137), [M2](https://github.com/AmanThuL/Luminex/issues/138), [M3](https://github.com/AmanThuL/Luminex/issues/139), [M4](https://github.com/AmanThuL/Luminex/issues/142), [M5](https://github.com/AmanThuL/Luminex/issues/144), [M6](https://github.com/AmanThuL/Luminex/issues/151) and
[interface gate B](https://github.com/AmanThuL/Luminex/issues/164)). Image formation, inspectable execution, temporal
reconstruction and the display boundary. These contracts are what every later rendering milestone
consumes: scene-linear pre-exposed HDR, a validating render graph, a frame-data path, engine-owned
motion and history, and explicit SDR, UI and capture domains.

**GPU-driven hybrid rendering** ([page](roadmap/gpu-driven-hybrid-rendering.md); epics
[M7](https://github.com/AmanThuL/Luminex/issues/123), [M8](https://github.com/AmanThuL/Luminex/issues/224), [M10](https://github.com/AmanThuL/Luminex/issues/234), [M11](https://github.com/AmanThuL/Luminex/issues/235), plus independent research candidates).
Scene scale and visible quality: shared GPU scene data, GPU visibility and clustered local
lighting, then shadows, screen-space and probe lighting, transparency and atmosphere, a scene-query
and reference-transport layer, dynamic global illumination and content residency.

**Codebase refactoring** ([module boundaries](roadmap/codebase-module-boundaries.md),
[subsystem and shader restructuring](roadmap/codebase-restructuring.md),
[RojoRHI interface port](roadmap/codebase-rojorhi-port.md); epics
[R1](https://github.com/AmanThuL/Luminex/issues/158), [R2](https://github.com/AmanThuL/Luminex/issues/166), [R3](https://github.com/AmanThuL/Luminex/issues/171), [R4](https://github.com/AmanThuL/Luminex/issues/179), [R5](https://github.com/AmanThuL/Luminex/issues/129)). Checked module layering, the
RHI as its own repository, Donut-style Core/Engine/Render/App subsystems and a port to the RojoRHI
v2 interface. R milestones add no rendering scope and run between rendering milestones.

**Editor experience** ([page](roadmap/editor-experience.md); epics
[UX1](https://github.com/AmanThuL/Luminex/issues/165), [UX2](https://github.com/AmanThuL/Luminex/issues/182), [UX3](https://github.com/AmanThuL/Luminex/issues/187), [UX4](https://github.com/AmanThuL/Luminex/issues/193), [UX5](https://github.com/AmanThuL/Luminex/issues/200), [UX6](https://github.com/AmanThuL/Luminex/issues/204)).
Make scene inspection, controls and diagnostic data understandable and reliable for a person at
the keyboard: one home per control, scenes as saved documents, one design system with light, dark
and system-following themes, reviewable proposals from automated sessions, and lab objects authored
in the scene document and moved with a viewport gizmo.

**Scene content** ([page](roadmap/scene-content.md); epic
[C1](https://github.com/AmanThuL/Luminex/issues/252)). The lab scenes as authored sets that show
the shipped image quality while keeping every probe the gates use, with generated assets fetched
at setup from pinned packs under a checked contract. It adds no rendering scope.

**Neural and learned rendering** ([page](roadmap/neural-rendering.md); epics
[N1](https://github.com/AmanThuL/Luminex/issues/208), [N2](https://github.com/AmanThuL/Luminex/issues/213), [N3](https://github.com/AmanThuL/Luminex/issues/214), [N4](https://github.com/AmanThuL/Luminex/issues/215)). Learned techniques as bounded
experimental studies with an oracle, a fallback, a hardware gate and an adopt, retain or defer
decision: an in-shader inference lab, learned reconstruction, vendor denoiser adapters, and learned
materials and caches.

**Cluster geometry** ([page](roadmap/cluster-geometry.md); epics
[G1](https://github.com/AmanThuL/Luminex/issues/216), [G2](https://github.com/AmanThuL/Luminex/issues/221), [G3](https://github.com/AmanThuL/Luminex/issues/230)). A crack-free cluster hierarchy built offline and
selected, culled and drawn on the GPU, then same-frame occlusion and hierarchy traversal, then a
measured decision on the surface path for pixel-scale triangles. G1 to G3 replaced the earlier
geometry milestone, [M9](https://github.com/AmanThuL/Luminex/issues/199), after the geometry direction review.

## Execution sequence

The cross-track delivery order, from the foundations onward:

M6.5 → R1 → interface gate B → UX1 → M7 → R2 → R3 → R4 → UX2 → UX3 → UX4 → UX5 → UX6 → R5 →
**C1 → N1 → G1 → G2 → M8 → G3 → M10 → M11**

The board's *Execution order* view shows the same sequence with each item's state. A step enters
after the preceding steps are accepted unless its track page names an earlier technical
prerequisite. Slices inside a milestone deliver in numerical order unless its page says otherwise.
Only one implementation plan is active at a time, and independent entry never starts a second one.

### Why this order

- **Contracts before consumers.** Foundations and gate B come first because M7 consumes their
  temporal, root-data, binding, synchronization and scene-identity contracts
  ([ADR 0021](decisions/0021-gpu-scene-handoff-contract.md)). R1 runs before the gate review so
  that the review reads the restructured tree.
- **Structure and editor work between rendering milestones.** R2 to R4 and UX2 to UX6 sit between
  M7 and N1 so new rendering and learned-pass code lands in the restructured tree, scenes are saved
  documents before the inference lab starts, and N1's surfaces are designed once in the new design
  system. They add no technical prerequisite to N1 and no rendering scope.
- **Scene sets before new rendering work.** C1 is placed first by priority, with no technical
  dependency in either direction: later milestones then build their fixtures and evidence on the
  sets and re-capture nothing because of an art change.
- **Cluster geometry before shadows.** Every shadow view multiplies the cluster candidates a
  frame must test, so G1 and G2 precede M8's cascades and atlas, and shadow views draw cluster
  geometry through G1.3's view records. G3 follows M8 by placement, not by prerequisite:
  technically it needs only G1 and the G1.1 probes, and it compares against the forward shading
  that exists when it starts.
- **Query and reference before real-time rays.** M10's scene-query and transport work needs only
  M7; real-time reflections follow it and M8's screen-space fallback. M11's residency work needs
  only M7 identity and measured content pressure, and its geometry pages need G1.2's hierarchy.
- **Learned rendering enters once.** N1 needs no M-slice, so it is the first study after the
  structural, editor and content work; N2 to N4 enter when their own prerequisites exist.

### Interleaving

Rows that enter when their own prerequisites exist, without a fixed step:

- [N2](https://github.com/AmanThuL/Luminex/issues/213) after N1; N3's reconstruction adapter after N1 and its denoiser after M10; N4
  candidates one at a time after N1 and each candidate's baseline. None is a condition of any M or
  G slice.
- Further R milestones after R5, between rendering milestones, adding no rendering scope; see
  [opening a further R milestone](roadmap/codebase-restructuring.md#opening-a-further-r-milestone).
- Area lights and stochastic direct lighting after M7.5, and the other
  [independent research](roadmap/gpu-driven-hybrid-rendering.md#independent-research-and-graduation-gates)
  behind its own gates; a D3D12 backend only under ADR 0007.
- [Offline pipeline editing](https://github.com/AmanThuL/Luminex/issues/242) is an unscheduled candidate with no
  step.

## Dependency picture

| Consumer | Needs | From |
|---|---|---|
| M7 | Temporal, root-data, binding, synchronization and scene-identity contracts | Foundations, gate B, ADR 0021 |
| G1 | M7.1 to M7.5 scene, visibility and lighting; M6 temporal contracts | GPU-driven, Foundations |
| G2 | G1.3's cluster path; M7.4's pyramid and oracle | Geometry, GPU-driven |
| M8 | G1.3 view records (M8.1, M8.2); M7 contracts (M8.3, M8.4) | Geometry, GPU-driven |
| G3 | G1 and the G1.1 probes (after M8 in the order) | Geometry, GPU-driven |
| M10 | M7 scene and light data; G1.2 proxies for baked meshes; M8 fallback for reflections | GPU-driven, Geometry |
| M11 | M10 for GI; M7 and G1.2 for residency | GPU-driven, Geometry |
| C1 | Scene documents (UX3, UX6); M7 generators | Editor, GPU-driven |
| N1 | Gate B only | Foundations, Neural |
| N2, N3, N4 | N1; M6.4 adapter pattern; M10 for the denoiser and transport oracle | Neural, GPU-driven |
| Any RHI addition | A named consumer slice and a conformance case, as a `rojo-rhi` change | Refactoring |

Each track page states its own dependencies in full, and each slice's gate governs acceptance.

## Delivery rules

Each milestone has one recognizable completion outcome. Use a few independently accepted slices
and keep implementation steps in the slice's tasks or pull request instead of new milestone
identifiers. A milestone starts from its epic issue, which decomposes the accepted boundary
without expanding it.

Every rendering slice includes a diagnostic fixture, relevant intermediate views, deterministic
seeds and camera tracks and a declared temporal warmup, plus raw or reference captures beside final
ones. Retain Sponza and MaterialLab integration checks. Freeze a device, resolution, content and
CPU, GPU and memory budget before measuring; 60 real frames per second is a planning target and
makes no performance claim until measured. Report full update, render, reconstruction and
composite cost, timing variation and unavailable counters. Track pipeline variants, cache misses
and compilation stalls when a slice introduces them. Grow depth, normal, roughness, motion and
identity outputs only for real consumers with shared meaning; add no speculative G-buffer. Each
feature states its fallback, overflow and reset behavior.

Identifiers are names, not ordinals; the execution sequence carries the order. ADRs, research and
other records dated before October 2026 use M9 for the pre-split geometry milestone, and records
dated before late September 2026 call scene documents UX2.

## Where status lives

State, order, dates and evidence are on the
[Luminex Roadmap board](https://github.com/users/AmanThuL/projects/2), with these views:

- *Execution order*: epics in delivery order with their state.
- *Timeline*: epics and slices from start to close.
- *Status board*: epics and slices in status columns, from Backlog through Next to Done.

Each milestone's issue holds its outcome, deliverables, exit gate, deferrals and the evidence
recorded for it. Conventions for the board and its issues are in
[documentation conventions](conventions/documentation.md).
