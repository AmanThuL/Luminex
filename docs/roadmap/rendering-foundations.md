# Rendering Foundations

**Status**: Accepted

Part I of the [rendering roadmap](../roadmap.md): M1 to M6.5 establish correct image formation,
inspectable execution, temporal reconstruction and the display boundary. These contracts support
[GPU-Driven Hybrid Rendering](gpu-driven-hybrid-rendering.md), which owns M7 onward. Shared
delivery rules and the cross-track order stay in the roadmap entry; state and evidence live on the
[board](https://github.com/users/AmanThuL/projects/2).

## Scope

| Foundation | What later rendering consumes | Milestones |
|---|---|---|
| Image formation | Linear materials, pre-exposed HDR, filtered assets and a single display transform | M4, M4.1 |
| Execution and inspection | Declared graph hazards and lifetimes, frame-data delivery, timing and a frame-correct editor | M5 to M5.5 |
| Motion and reconstruction | Previous rendered-frame state, reset and exposure rules, active and output extents, capture domains | M6.1 to M6.5 |

M1 to M3 built the project baseline, the renderer skeleton and the first scene content and forward
lighting. This track stops short of GPU scene ownership, visibility, local-light scaling,
transparency, shadows beyond the existing directional map, and ray tracing; those belong to later
tracks.

## Technique direction

- **Image formation.** Lighting runs in scene-linear space on pre-exposed FP16 HDR. Materials follow
  glTF metallic-roughness with GGX direct lighting, diffuse and specular IBL and reversed-Z depth.
  Nothing upstream of the display transform encodes sRGB; the transform is replaceable and the
  SDR, UI and capture domains are explicit
  ([ADR 0006](../decisions/0006-scene-linear-image-formation.md),
  [ADR 0019](../decisions/0019-display-domains-and-edr.md)).
- **Render graph.** A small validating graph over logical textures and buffers: declared
  per-subresource uses, read-before-write validation, dead-pass culling from declared sinks,
  conservative aliasing of one-frame transients, deterministic text dumps and an inspector over the
  compiled record ([ADR 0005](../decisions/0005-render-graph.md),
  [ADR 0008](../decisions/0008-transient-graph-resources.md)). Compute, storage, copy and barrier
  contracts exist because exposure, bloom and later GPU-driven work need them.
- **RHI shape.** The RHI keeps its object model and adds one typed frame-data path:
  `bindFrameData` over growable frame-slot pages, with `bindBuffer` for static reuse and no
  `setUniforms` ([ADR 0010](../decisions/0010-execution-model-partial-reshape.md)). A measured
  prototype of a GPU-address-first model decided this; its evidence is frozen at the tag
  `m5.1-noapi-evidence` and no experimental source lives on `main`. Conformance is the portability
  gate for any future backend ([ADR 0009](../decisions/0009-checkpoint-a-conformance.md)).
- **Temporal state.** Previous means the previous valid rendered frame, not the last occupant of a
  frame slot. Shared events carry reset reasons and each history chooses clear, resample or
  exposure correction. Temporal inputs name their color, depth and resolution domains. Camera and
  rigid-object motion are required; unsupported skinning, morphs and deformation are explicitly
  invalid, never silently zero motion
  ([ADR 0013](../decisions/0013-temporal-motion-and-history-contract.md)).
- **Reconstruction.** Native TAA and TAAU are the default and the reference, with exposure
  correction and an inspectable raw bypass. Temporal targets allocate at output extent and
  render-scale changes reuse that capacity; dynamic resolution follows a bounded GPU-time
  controller with hysteresis
  ([ADR 0014](../decisions/0014-temporal-reconstruction-and-exposure-correction.md),
  [ADR 0016](../decisions/0016-active-render-extent-and-resolution-control.md)). MetalFX is a
  replaceable, capability-selected adapter over the same engine-owned contract, and vendor packing
  stays inside the adapter ([ADR 0017](../decisions/0017-vendor-reconstruction-capability.md)).
- **Alpha and reactive masks.** Tests grow with supported materials. Masked coverage is shared;
  blended transparency waits for M8 ([ADR 0018](../decisions/0018-masked-material-coverage.md)).
- **Editor as an observer.** The editor workspace, Performance panel and Render Graph window read
  retained, frame-correct data. Rolling timings and the exact newest-retired frame stay distinct
  time domains, and the Render Graph owns a detached native window.

## Interface gate B

Before M7, interface gate B verified conformance to ADR 0010 and approved the temporal, root-data,
binding, synchronization, capability and minimal scene-identity semantics that M7's first consumers
need ([ADR 0021](../decisions/0021-gpu-scene-handoff-contract.md)). It froze no future GPU-scene
layout and adopted no new submission capability. A D3D12 backend, when scheduled, must pass
conformance and reproduce the PBR, HDR and TAA frame without redefining shared semantics; another
backend or an EDR adoption is not a gate. Review: [issue](https://github.com/AmanThuL/Luminex/issues/164).

## Retained decisions and deferrals

- **GPU work submission.** The M5.6 experiment closed as a reliability failure with no accepted
  performance conclusion ([ADR 0012](../decisions/0012-gpu-submission-defer.md)); no submission
  path is adopted and ICB is not preselected. Source and the historical plan are frozen at the tag
  `m5.6-gpu-submission-evidence`. Any adoption needs a demonstrated correction, exact-artifact
  validation, a new freeze and a full paired collection with honest capability coverage.
- **EDR.** Adoption is deferred where evidence is insufficient; platform output never changes
  upstream scene, exposure or temporal semantics.
- **Frame generation, full animation, transparent materials, scalable shadows, atmosphere and
  opaque-path experiments** are outside this track; see the independent research in
  [GPU-Driven Hybrid Rendering](gpu-driven-hybrid-rendering.md#independent-research-and-graduation-gates).
- **Evidence limits.** Some foundation milestones closed with recorded exceptions or follow-ups
  (screenshot-hash drift, manual MetalFX switching review, shader-validation bloom usage reports).
  Each lives in its milestone's issue and gives no permission to relax a later slice's validation.

## Milestones

- M1 · Foundation → https://github.com/AmanThuL/Luminex/issues/137
- M2 · Renderer skeleton → https://github.com/AmanThuL/Luminex/issues/138
- M3 · Scene content and forward lighting → https://github.com/AmanThuL/Luminex/issues/139
- M4 · Correct image formation → https://github.com/AmanThuL/Luminex/issues/142
- M5 · Execution substrate and observability → https://github.com/AmanThuL/Luminex/issues/144
- M6 · Temporal and display foundation → https://github.com/AmanThuL/Luminex/issues/151
- Interface gate B · Foundation handoff review → https://github.com/AmanThuL/Luminex/issues/164
- Postmortem · Low shadow contrast → https://github.com/AmanThuL/Luminex/issues/140
- Postmortem · Blocky bloom and studio reflections → https://github.com/AmanThuL/Luminex/issues/154
