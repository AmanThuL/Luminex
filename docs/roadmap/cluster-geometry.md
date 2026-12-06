# Cluster Geometry

**Status**: Accepted

Part VI of the [rendering roadmap](../roadmap.md) owns cluster geometry: a crack-free cluster
hierarchy built offline, selected, culled and drawn on the GPU, and the visibility and surface work
that moves it toward pixel-scale triangles. It replaces M9, "Geometry LOD and surface-path
experiments", after the [geometry direction review](../research/2026-10-01-geometry-direction-review.md)
compared that milestone with Nanite in current Unreal Engine source. Documents dated earlier use M9
for the pre-split milestone. These are accepted future boundaries, not shipped capabilities.

## Placement and ownership

The roadmap entry's [execution sequence](../roadmap.md#execution-sequence) owns the cross-track
order: N1 → G1 → G2 → M8 → G3 → M10 → M11. Each shadow view multiplies the cluster candidates a
frame must test, so G2 precedes M8's cascades and atlas; G3 follows M8 by placement, not by prerequisite: technically it needs
only G1 and the G1.1 probes, and it compares against the forward shading that exists when it starts. Only one implementation plan is active at a time.

[GPU-Driven Hybrid Rendering](gpu-driven-hybrid-rendering.md) owns the scene, visibility and
lighting contracts these slices consume (M7), the shadow views that draw cluster geometry (M8.1,
M8.2), the ray-query proxies (M10) and residency, including geometry pages (M11). This part owns the
hierarchy, its bake and oracle, cluster culling and raster, same-frame occlusion, hierarchy
traversal and the surface-path decision. Part II states the hardware floor; G1 and G2 run on every
Metal 4 device, and G3.3 needs Apple M2 or later.

## Shared rules

- Ordinary raster and Forward+ stay the reference and the default. A cluster path is off by default
  until a gate adopts it, and existing scenes render unchanged with it off. Whether its entries sit
  beside the existing scene shaders or in a pass family of their own is the G1 plan's decision
  under [ADR 0027](../decisions/0027-scene-pass-deduplication-defer.md)'s twin rule. Sponza and
  MaterialLab integration checks run with the path off.
- Correctness gates are set equality against a CPU mirror, counter reconciliation, an independent ID
  render and exact images with temporal reconstruction off. LOD output cannot equal the ordinary
  path, so it is gated on geometric deviation derived from its own selection threshold: stored error
  bounds measured deviation at bake time, the GPU cut equals the CPU mirror at every threshold, and
  the rendered cut stays within a declared multiple of it. Every factor is declared and frozen
  before the scored measurement. Color difference and flicker are reported, never gated.
- Metal has no multi-draw with a GPU-read count. Visible clusters are drawn with one draw per
  pipeline state; per-cluster indirect command buffers are not used.
- Every buffer the GPU fills has an explicit capacity, counted overflow and a visible diagnostic;
  forced overflow is safe. Counters are written by the shaders and read back at retirement.
- Content is fetched at setup from pinned sources with license and provenance. Alpha-masked and
  aggregate geometry stays outside cluster LOD and draws through the ordinary path; San Miguel is
  the recorded hard case.
- An RHI addition is a `rojo-rhi` change with a named consumer slice and a conformance case.
  Experiment source follows the `exp/<topic>` rule; conclusions and adopted code return to `main`.
- Measurements freeze the device, content, resolution and method, and are published with them.

## Dependency map

| Area | Required foundation | Independent ordering |
|---|---|---|
| G1 cluster geometry | M7.1 to M7.5 and M6 temporal contracts | G1.1 → G1.2 → G1.3 → G1.4; planned without an RHI change |
| G2 scalable visibility | G1.3; the M7.4 pyramid and oracle | G2.1 and G2.2 in either order; before M8 in the accepted order |
| G3 surface path | G1 and the G1.1 probes; `rojo-rhi` additions | G3.1 → G3.2 → G3.3; M10 builds G3.1's module if it starts first |
| M8.1, M8.2 shadow views | G1.3 view records | Owned by Part II |
| M10 proxies | G1.2 bake | Owned by Part II |
| M11 geometry pages | G1.2 addressing and residency table | Owned by Part II, after texture mips |

## Direction by milestone

- **G1 · cluster geometry.** Dense scenes render through a crack-free cluster hierarchy that the GPU
  selects and the existing forward path draws, with a published native-Metal measurement table, while
  ordinary raster remains the reference. Four slices in order: dense licensed fixtures, a
  GeometryLab and forward baselines (including a triangle-size timing sweep and a masked-material
  probe that inform G3); an offline bake over a pinned, maintained clusterization library with a CPU
  cut oracle, one hierarchy per glTF primitive and a fixed-error proxy per mesh; cluster and group
  tables, a flat GPU cut and a single-draw raster back end; and a tuned error metric with the
  published measurements. Deferred from G1: per-cluster occlusion and hierarchy traversal to G2, a
  visibility buffer and compute rasterization to G3, quantized payloads, pages and streaming to M11,
  mesh-shader execution to independent research, and alpha-masked geometry, deformation and general
  asset tooling.
- **G2 · scalable visibility.** Culling cost follows visible detail beyond the flat pass's knee,
  and occlusion loses nothing within a frame. G2.1 adds two-phase occlusion for instances and
  clusters, extending the M7.4 ID oracle; G2.2 traverses the baked group hierarchy with one
  indirect dispatch per level and explicit queue budgets. They need only G1.3 and run in either
  order; the flat pass and single-phase occlusion remain as oracle and fallback. Deferred:
  light-space occlusion for shadow views to M8, an instance hierarchy until counts require one,
  and persistent-thread traversal, which depends on scheduler behavior no API defines.
- **G3 · surface path for pixel-scale triangles.** A measured decision on shading and rasterizing
  pixel-scale triangles on Apple GPUs, recorded as adopt, retain or defer per workload, with Forward+
  as the reference. G3.1 builds indexed material-texture access and a reconstruction module for
  barycentrics, attributes and gradients (M10's hit shading consumes the same module); G3.2
  compares a visibility target and resolve with forward shading; G3.3 studies a compute rasterizer
  using a 64-bit atomic maximum. G3.2 proceeds only if the G1.1 probes show a small-triangle or
  masked cost a resolve could remove; otherwise G3.2 and G3.3 close as defer with that evidence.
  G3.3 first probes the driver defect in which fragment-stage texture atomics are dropped. Deferred:
  a visibility buffer for all opaque geometry and a compact G-buffer, reached only through a
  measured result, and material classification, which one material model does not need.

## Boundaries and deferrals

Cluster acceleration structures do not exist in Metal, so ray queries trace the G1.2 proxies.
Foliage, deforming geometry, tessellation and mesh-shader execution are placed in Part II's
[independent research](gpu-driven-hybrid-rendering.md#independent-research-and-graduation-gates).
Translucent materials on baked meshes follow M8.4. No slice here makes a capability above the Metal 4
baseline mandatory.

## Milestones

- G1 · Cluster geometry → https://github.com/AmanThuL/Luminex/issues/216
- G2 · Scalable visibility → https://github.com/AmanThuL/Luminex/issues/221
- G3 · Surface path for pixel-scale triangles → https://github.com/AmanThuL/Luminex/issues/230
- M9 · Geometry LOD and surface-path experiments (retired into G1–G3) → https://github.com/AmanThuL/Luminex/issues/199
- Candidate · Mesh-shader execution study → https://github.com/AmanThuL/Luminex/issues/241
- Candidate · Octahedral impostors and merged far-field proxies → https://github.com/AmanThuL/Luminex/issues/240
- Candidate · Compute tessellation, displacement baking and deforming geometry → https://github.com/AmanThuL/Luminex/issues/246
