# GPU-Driven Hybrid Rendering

**Status**: Accepted

Part II of the [rendering roadmap](../roadmap.md): M7, M8, M10, M11 and independently gated research
grow scene scale and visible rendering quality on the contracts in
[Rendering Foundations](rendering-foundations.md). Cluster geometry, formerly M9, is owned by
[Cluster Geometry](cluster-geometry.md). These are accepted boundaries; later milestones are not
shipped capabilities. Numerical order alone does not determine when an area may start.

## Placement and ownership

[Editor Experience](editor-experience.md#placement-and-ownership) owns the delivery order of the
editor work around M7, and [Neural and Learned Rendering](neural-rendering.md#placement-and-ownership)
owns the order after M7: N1 → G1 → G2 → M8 → G3 → M10 → M11. That order sets priority; the gates
here are unchanged. Interface gate B admitted M7.1 and
[ADR 0021](../decisions/0021-gpu-scene-handoff-contract.md) records the minimal scene-identity and
update semantics the first consumers must implement. The foundation's recorded exceptions and
follow-ups do not silently become prerequisites of these milestones. The
[architecture](../architecture/overview.md) owns current implementation details.

## Dependency map

This table summarizes the prerequisites below; each area's own gate governs acceptance. Eligible
areas can be ordered independently within the accepted delivery order, while only one
implementation plan may be active.

| Area | Required foundation | Independent ordering |
|---|---|---|
| M7 scene, visibility and lighting | Gate B → M7.1; M7.2 → M7.3 → M7.4 | M7.5 can follow M7.1 before the visibility slices |
| G1–G3 cluster geometry | Owned by [Part VI](cluster-geometry.md#dependency-map) | G1 and G2 precede M8 and G3 follows it in the accepted order |
| M8 shadows and composition | M7 scene/lighting, M6 temporal; depth/HZB and surface guides for screen-space effects; G1.3 view records for cluster geometry in shadow views | M8.1 → M8.2; M8.3 and M8.4 need only M7; M8.5 follows M8.4 |
| M10 query and transport reference | M7 scene/light data, M6 temporal/capture | Query/reference work need not wait for cluster geometry or all of M8 |
| M10 real-time reflections | Query/reference gates, then M8 SSR/probe fallback | Budget tracing, denoising and composition together |
| M11 GI | M10 query/reference/denoising and shared temporal/light contracts | Accepted separately from content residency |
| M11 residency | M7 identity/safe updates and measured content pressure; G1.2's baked hierarchy for geometry pages | Ordinary loading/mip streaming need not wait for M10 or GI |
| Independent extensions/research | Their own fallback, oracle, budget and host gates below | Area lights and stochastic direct lighting follow M7.5; learned-rendering slices are owned by [Part V](neural-rendering.md#dependency-map) |

**Hardware floor.** Mesh shaders and ray tracing run on every Metal 4 device. Apple M3/A17 Pro or
later adds their hardware acceleration, GPU-sized mesh draws and mesh grids above 1,024
threadgroups; Apple M2 or later adds the 64-bit atomic minimum and maximum a compute rasterizer
needs; GPU neural acceleration requires M5/A19 Pro or later. Every slice that depends on one of
these says so and keeps a path for earlier Apple Silicon.

The first scaling reference is the current raster, material and temporal frame. Later surface, ray
and cache paths must consume the same meanings for material, light, motion and exposure. Introduce
a shared guide or RHI capability with its first real consumer and keep its fallback inspectable.

## M7 — Scalable scene and direct lighting

M7 finishes when five slices pass: shared GPU scene data (M7.1), a CPU visibility reference with an
indirect-draw baseline (M7.2), GPU frustum visibility with measured work generation (M7.3),
conservative previous-frame occlusion (M7.4) and clustered point and spot lighting (M7.5). LOD,
transparency and advanced command mechanisms do not extend its boundary.

- **Sequence.** Gate B → M7.1 → M7.2 → M7.3 → M7.4; M7.5 can follow M7.1 without waiting for the
  visibility slices.
- **Reference before optimization.** M7.2's CPU oracle and indirect baseline give the GPU path a
  measured reference, and it reuses the paired workload/oracle contract of the frozen M5.6
  experiment without touching its artifacts. Validate GPU classification, CPU command count and
  full-frame benefit separately; native-host timings never establish production speedups. A
  GPU-generated default is adopted only on representative production evidence, with a CPU or
  batched fallback preserved and remaining per-object encoding disclosed. ICB is optional.
- **Occlusion is approximate and bounded.** Previous-frame HZB occlusion is strict where view and
  coverage are unchanged or invalidated and bounded by a recovery deadline under continuous motion.
  An independent unculled ID reference measures falsely rejected instances. Two-phase occlusion,
  which recovers newly visible geometry within the frame, belongs to G2.1.
- **Clustered lighting.** Point and spot units and a small direct loop come first as the reference;
  clustered Forward+ shading over GPU-built per-froxel lists follows, with explicit per-cluster and
  global capacities, a visible overflow policy, a per-pixel missed-light oracle and a CPU list
  mirror. No local shadows or area-light model is required.
- **Deferred from M7.** Cluster LOD to G1, basic transparency to M8, area lights to the independent
  extension below, streaming and general residency to M11, meshlets, cascaded or cached shadows,
  ray queries and dynamic GI.

## M8 — Shadows, indirect-lighting floor and environment

M8 finishes when five slices pass, extending the shared frame with visible quality gains and bounded
costs:

- **M8.1, M8.2 shadows.** Stable sun cascades with per-cascade culling, PCF and corrected PCSS, then a
  budgeted local-light shadow atlas with deterministic allocation, eviction and invalidation.
  Shadow views draw cluster geometry through G1.3's view records, with the ordinary path as
  reference. Overflow degrades to unshadowed lights without holes.
- **M8.3 screen-space and probe lighting.** GTAO-class occlusion (a visibility-bitmask form is
  preferred) and SSR over the M7.4 HZB with a local reflection-probe or sky fallback. The shared
  depth, normal and roughness guides are extra outputs of the forward pass and do not wait for G3's
  surface-path decision; guides grow only for these consumers.
- **M8.4 transparency.** Sorted premultiplied Forward+ transparency lit through the clustered path,
  then refraction, reactive masks for the temporal contract and baseline particles. It supersedes
  [ADR 0018](../decisions/0018-masked-material-coverage.md) explicitly. Transparent fog and
  transmittance integration wait for it.
- **M8.5 atmosphere and fog.** Sky and atmosphere LUTs, analytic height fog, then temporal froxel
  fog with opaque and transparent transmittance integration.
- **Sequence.** M8.1 → M8.2; M8.3 and M8.4 need only M7 and may follow M8.1 in either order;
  M8.5 follows M8.4. Extend LightLab, TransportLab, TransparencyLab and a bounded OutdoorLab only
  for these checks.
- **Deferred from M8.** Area lights, a page-cached shadow atlas, clouds and weather, advanced OIT,
  opaque-path replacement, hardware ray effects, stochastic direct lighting and full specialist
  material systems.

## M10 — Hybrid scene query and reference transport

Optional scene queries and a deterministic transport oracle validate shared materials and lighting
before any real-time ray signal is adopted. After M7 scene and light data and the M6 temporal and
capture contracts, first validate acceleration-structure build, refit and compaction, inline
queries, proxy classes and mismatch views; then add canonical BSDF and light sampling and a
progressive path-trace oracle in TransportLab. Neither waits for cluster geometry or all of M8.

Real-time reflections follow those gates and M8's SSR and probe fallback, with an inspectable
native temporal and spatial denoiser and a capability-selected vendor-adapter boundary;
[N3](https://github.com/AmanThuL/Luminex/issues/214) supplies the MetalFX denoising adapter over M10's signal. Metal has no cluster-level
acceleration structure, so baked meshes are traced through the fixed-error proxies from G1.2, with
a mismatch view comparing raster and ray LOD. Hit shading uses the reconstruction module of G3.1,
built in M10 if it starts first. Hardware-accelerated traversal requires M3/A17 Pro or later.
Inline ray queries compile to Metal at the pinned Slang while ray-tracing pipeline stages do not,
so the M10 plan stays on inline queries or records how it reaches other stages before measurement.
Budget acceleration structures, tracing, hit shading, denoising and composition together; unsupported
geometry has a visible fallback, and disabling RT preserves material and light semantics.

Deferred: ray-only default rendering, stochastic direct-light replacement, production dynamic GI,
mandatory vendor denoising and sparse residency.

## M11 — Dynamic GI and content residency

Two areas, accepted separately, neither making high-end hardware mandatory.

- **GI.** After M10's query, reference and denoising work, establish a portable probe-volume floor
  (DDGI-class irradiance and distance probes need no hardware ray tracing). Then evaluate one
  cascaded-probe, surfel or hashed world-space radiance cache with explicit time, memory and update
  budgets; radiance cascades and learned caches stay research until that comparison exists.
  Adoption must materially improve on the floor and define a transparent and froxel fallback.
- **Residency.** Can start after M7 identity, safe updates and measurable content pressure, without
  waiting for M10 or GI. Build one request, install and budget substrate over Metal fast resource
  loading, proved on ordinary loading and mip streaming with a renderer-written tile-feedback
  buffer. Geometry pages follow on the same substrate: G1.2's hierarchy re-baked into fixed-size
  pages with quantized payloads, GPU-written requests from cluster culling and a resident coarse
  level, re-running G1's cluster gates on the new payload. Sparse pages need evidence that ordinary
  streaming is insufficient.

Forced content budgets degrade to resident coarse data without holes or use-after-free.

## M9 — retired

M9, "Geometry LOD and surface-path experiments", was retired after the
[geometry direction review](../research/2026-10-01-geometry-direction-review.md). Its scope is now
G1 to G3 in [Cluster Geometry](cluster-geometry.md): the cluster hierarchy, GPU selection and
raster in G1, same-frame occlusion and traversal in G2, and the surface path in G3. M8, M10 and M11
keep their identifiers, and nothing reuses M9. Record: [issue](https://github.com/AmanThuL/Luminex/issues/199).

## Independent research and graduation gates

Learned-rendering studies, including the tiny-network inference lab, learned reconstruction,
denoiser adapters and material distillation, are owned by [Part V](neural-rendering.md) with their
own gates; they are not conditions of any M-slice. These are optional studies, not commitments to
all ideas. Every study freezes a target, fallback, budget, oracle and debugging surface before
measurement, compares APIs on the same device where possible (cross-device results describe
systems), preserves immutable `exp/<topic>` evidence and graduates production changes through an
explicit roadmap or ADR decision.

- **Area lights** are a separate light-model extension after M7.5: select one shape, evaluation
  method, units and numerical or image reference before implementation; shadow support needs its
  own boundary. Not implied by point and spot clustering. [Candidate](https://github.com/AmanThuL/Luminex/issues/236).
- **Stochastic direct lighting** (ReSTIR-DI or MegaLights class) is a study after M7.5 with the
  clustered path as reference; its shadowed variant needs M10 queries, and the shadow-map variant
  may precede them. [Candidate](https://github.com/AmanThuL/Luminex/issues/245).
- **Splat layer and hybrid mesh/splat selection** need M8.4's transparency contract and a color
  and exposure rule; hybrid selection also needs paired representations, an error oracle and G1's
  hierarchy, and no published recipe exists. Splat conformance stays a separate pinned-specification
  corpus and reference tool. [Candidate](https://github.com/AmanThuL/Luminex/issues/244).
- **Work Graphs and device-generated commands.** D3D12 Work Graphs are reported to have stopped
  advancing beyond Shader Model 6.9, with a spec-only successor targeting a 2027 preview; Vulkan
  device-generated commands have uneven driver support. Either study needs the basic submission
  benchmark and a same-device comparison, and Metal indirect command buffers already cover the
  GPU-generated-command case. [Work Graphs](https://github.com/AmanThuL/Luminex/issues/248),
  [device-generated commands](https://github.com/AmanThuL/Luminex/issues/238).
- **Mesh-shader execution** is a study after G1.3 over the same visible-cluster list; it needs a
  Slang upgrade or the authoring rules in the geometry direction review, and is adopted only on
  paired evidence. [Candidate](https://github.com/AmanThuL/Luminex/issues/241).
- **Page-cached shadow atlas** (VSM-style) follows M8.2, because cluster-granular culling is what
  makes page rendering cheap. [Candidate](https://github.com/AmanThuL/Luminex/issues/243).
- **Octahedral impostors and merged far-field proxies** are the study for alpha-masked foliage,
  which cluster LOD excludes. [Candidate](https://github.com/AmanThuL/Luminex/issues/240).
- **Compute tessellation, displacement baking and deforming geometry** wait for content and a
  skinning owner, which no milestone provides. [Candidate](https://github.com/AmanThuL/Luminex/issues/246).
- **Async scheduling** needs measured overlap plus a matching serial fallback.
  [Candidate](https://github.com/AmanThuL/Luminex/issues/237).
- **Adaptive voxel OIT** stays research. [Candidate](https://github.com/AmanThuL/Luminex/issues/247).
- **Frame generation** stays research; it also needs stable real-frame timing, frame identity,
  latency and UI pacing, with MetalFX Frame Interpolation as the concrete Metal candidate once
  those exist. [Candidate](https://github.com/AmanThuL/Luminex/issues/239).

## Milestones

- M7 · Scalable scene and direct lighting → https://github.com/AmanThuL/Luminex/issues/123
- M8 · Shadows, indirect-lighting floor and environment → https://github.com/AmanThuL/Luminex/issues/224
- M9 · Geometry LOD and surface-path experiments (retired into G1–G3) → https://github.com/AmanThuL/Luminex/issues/199
- M10 · Hybrid scene query and reference transport → https://github.com/AmanThuL/Luminex/issues/234
- M11 · Dynamic GI and content residency → https://github.com/AmanThuL/Luminex/issues/235
