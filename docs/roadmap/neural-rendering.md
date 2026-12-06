# Neural and Learned Rendering

**Status**: Accepted

Part V of the [rendering roadmap](../roadmap.md) owns learned techniques as bounded experimental
features over the shared scene, material, light and temporal contracts. The
[2026-09-14 direction review](../research/2026-09-14-rendering-direction-review.md) motivates it:
Metal 4 ships first-party in-shader tensor operations and an ML command encoder, vendor
reconstruction and denoising are default on every platform, and the shading-language toolchain does
not yet reach Apple's path. These are accepted study boundaries. They are neither shipped
capabilities nor a commitment to every idea.

## Placement and ownership

The roadmap entry's [execution sequence](../roadmap.md#execution-sequence) owns the cross-track
order: N1 follows the structural and editor milestones and precedes G1, with N2 to N4 entering when
their prerequisites below exist. The structural and editor steps before N1 add no technical
prerequisite to it. Only one implementation plan is active at a time, so N-slices interleave with M
and G slices rather than run beside them. Part II's dependency map still governs the M-slices; this
order changes priority and does not change their gates.

Rendering Foundations owns the temporal, exposure and display contracts every learned pass
consumes. GPU-Driven Hybrid Rendering owns the raster, query and cache paths that supply signals.
This part owns learned-technique slices, weight provenance, the training substrate policy and the
hardware gates. Vendor reconstruction stays behind the M6.4 adapter boundary; N3 adds the denoiser
adapter in the same pattern.

**Hardware floor.** Part II states the floor for mesh shaders, ray tracing and 64-bit atomics. GPU
neural acceleration requires the per-core neural accelerators of M5/A19 Pro or later; on earlier
Apple GPUs the same tensor code runs on ordinary shader ALUs. The recorded development machine has
no neural accelerators, so N1 validates correctness, overhead and fallback there and records
acceleration as unavailable until an M5-class device exists.

## Shared rules

- Every learned pass names an analytic or reference oracle, an ordinary-shader fallback, a frozen
  budget, a capability query and a removal path before measurement. A study closes with an explicit
  adopt, retain or defer decision; adoption returns through a roadmap or ADR change.
- Training runs offline on a rented CUDA host or in MLX on the Mac. CUDA is a training substrate,
  never an RHI backend or an App dependency. Training scripts, dataset manifests, seeds and
  recorded GPU-hours live with the study; trained weights are pinned assets with provenance and
  hashes like fetched content, never committed binaries of unknown origin.
- Weights export as a flat tensor container with a layout descriptor. A CPU numerical oracle in
  Core or Asset loads the same weights and is the source of truth for every GPU path; numerical
  agreement is a gate before any image or cost claim.
- Slang remains the shader source of truth. Metal tensor code that Slang cannot emit is authored in
  MSL only under the bounded exception in
  [ADR 0022](../decisions/0022-msl-tensor-module-exception.md); each such module keeps a plain FP16
  Slang path against the same oracle.
- Measure whole-pass cost including conversion, packing and data movement, plus memory and
  warm and cold behavior. Report accelerator numbers only from a device that has one, and never
  infer hardware acceleration from API availability.
- Capture sequences may serve as datasets; they carry the same declared warmup, seeds and camera
  tracks as other evidence. Learned passes expose the same intermediate views and reset reasons as
  the native paths they compare against.
- Learned output never changes scene-linear lighting rules, pre-exposure, the display transform or
  the SDR, UI and capture domains; a learned pass consumes named engine signals and returns a
  signal with the same meaning.

## Dependency map

| Study | Required foundation | Independent ordering |
|---|---|---|
| N1 inference lab | Gate B; no M-slice | First N study; N1.1 → N1.2 → N1.3 → N1.4 on the recorded machine; the acceleration gate needs an M5-class device |
| N2 learned reconstruction | N1; M6 temporal and capture contracts | Does not wait for M7 to M11 or G1 to G3; training needs a rented or local GPU |
| N3 denoiser and reconstruction adapters | N1; M6.4 adapter pattern; M10 noisy signal for the denoiser | The reconstruction adapter part can precede M10 |
| N4 learned materials, compression and caches | N1; per candidate: MaterialLab, TextureBake, M10 oracle | Candidates are accepted separately; the material residual can precede M7 |
| Cross-API port | Validated Windows host and the D3D12 backend (ADR 0007) | Never before the backend |

## Studies

- **N1 · in-shader inference lab.** One fixed tiny network evaluates correctly and measurably
  inside a representative rendering pass through every Metal execution path, with a CPU oracle and a
  capability fallback. Four slices in order: the frozen network, weight container and CPU oracle
  before any GPU code; plain FP16 Slang in-pass evaluation, which is the fallback every later path
  selects; an MSL tensor-operation path, which starts only once ADR 0022 is accepted; and the same
  network as an exported package through the ML command encoder, closing with a viability report on
  which paths suit fragment-stage use. All GPU paths agree with the oracle within a declared
  tolerance; fallback selects the Slang path when tensor support or acceleration is absent. Deferred
  from N1: any trained consumer, quantization beyond FP16 and INT8, a general operator library,
  network IR or compiler, and D3D12 or Vulkan implementations.
- **N2 · learned reconstruction.** A reconstruction network trained on the renderer's own capture
  sequences is compared with native TAAU at matched output extent. Dataset generation from
  sequences, a reproducible training recipe following an open upscaling design, a capability-selected
  third reconstruction mode consuming the same temporal inputs, and offline comparison through the
  existing FLIP tooling. Native TAA stays the default and reference, and the decision states the
  workloads and extents covered. Deferred: frame interpolation, vendor-specific network formats and
  training on content the repository cannot pin.
- **N3 · denoiser and reconstruction adapters.** Vendor denoising and reconstruction are replaceable
  adapters over engine-owned signals, each with a native reference and offline comparison: a
  MetalFX denoising adapter over M10's noisy signal, a native temporal and spatial denoiser as
  reference, an offline Open Image Denoise reference and source, confidence and rejection views.
  The adapter never redefines light, exposure or temporal semantics. Deferred: vendor denoising as
  a required path and frame interpolation.
- **N4 · learned materials, compression and caches.** Candidates enter one at a time, each with its
  own oracle and baseline: a neural residual over the analytic material against the BRDF oracle,
  neural texture decode against the baked block-compressed baseline, an inference-only irradiance or
  probe volume against the M10 transport oracle, and an online-trained radiance cache after M10 on
  an M5-class device. Each reports absolute and relative error, energy behavior, memory, training
  accounting and whole-pass cost, and a result where the analytic or baked path wins is published.
  Deferred: broad material-graph coverage, architecture search, a budget-aware compiler, and
  RT-gated neural geometry until M10 exists.

## Cross-API and hardware policy

| Investment | Unlocks | When justified |
|---|---|---|
| M5-class Mac | Neural-accelerator measurements; third-generation Apple ray tracing | When N1 reaches its acceleration gate, not before N1 starts |
| Rented CUDA GPU | Training at hourly cost | With the first trained consumer |
| Windows GPU host | D3D12 backend validation; a Linear Algebra port of N1 | Only when the D3D12 backend is scheduled under ADR 0007 |

A D3D12 implementation targets the Linear Algebra feature (the cooperative-vector proposal is
superseded), and only after the backend passes conformance. Vulkan remains design evidence.

## Boundaries and deferrals

Generative world models replace the renderer and are out of scope. Black-box vendor networks enter
only as adapters. Splat conformance and hybrid mesh/splat selection stay in Part II's
[independent research](gpu-driven-hybrid-rendering.md#independent-research-and-graduation-gates). No
learned pass may become a correctness dependency of scene, material, temporal or display semantics,
and no bespoke IR, operator library or shader compiler is built.

## Milestones

- N1 · In-shader inference lab → https://github.com/AmanThuL/Luminex/issues/208
- N2 · Learned reconstruction study → https://github.com/AmanThuL/Luminex/issues/213
- N3 · Denoiser and reconstruction adapters → https://github.com/AmanThuL/Luminex/issues/214
- N4 · Learned materials, compression and caches → https://github.com/AmanThuL/Luminex/issues/215
