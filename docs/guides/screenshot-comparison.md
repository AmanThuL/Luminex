# Frozen screenshot comparison

**Status**: Implemented

[The comparator](../../Tools/Screenshots/compare.py) compares existing parent/candidate captures;
it does not render, replace reference images, or update the strict SHA-256 runner. Install Pillow
from [the temporal comparison requirements](../../Tools/TemporalCompare/requirements.txt).

## Reproduce the C1 image hashes

Use the Release Metal 4 App with the assets from `xmake setup`. The runner checks the loaded
document hashes, renders 32 frames per row at 1280 × 720 and compares the complete BMP bytes.
Each set of five rows covers Off at full scale and Native TAA and MetalFX at full and half scale.
Choose a new output directory for each invocation.

```sh
app="$PWD/build/macosx/arm64/release/App"
refs="$PWD/Tools/Screenshots"
python3 "$refs/parity.py" --app "$app" --output /absolute/evidence/catalog
python3 "$refs/parity.py" --app "$app" --light-lab \
  --reference "$refs/light-lab-reference.json" --output /absolute/evidence/light-lab
python3 "$refs/parity.py" --app "$app" --visibility-lab \
  --reference "$refs/visibility-lab-reference.json" --output /absolute/evidence/visibility-lab
```

The catalog covers Sponza, MaterialLab and TemporalLab. The two additional runs cover LightLab
and VisibilityLab. All 25 rows repeated in three rounds on an Apple M3 Max with RojoRHI 1.2.0.
A fourth pass matched the 15 catalog and five VisibilityLab rows. In LightLab, both Native
TAA scales and full-scale MetalFX differed. The reference files retain the three-round hashes.
The pre-C1 tag preserves the earlier documents and hashes for comparison.
[Frozen pre-C1 tree](https://github.com/AmanThuL/Luminex/tree/c1-pre-scene-sets)

## Run and retain evidence

The default `strict` profile preserves the original per-image gate: at most 1% of pixels differ
in any RGB channel, and at most 0.05% differ by more than eight code values. Equality at either
boundary passes. All comparisons use opaque, 8-bit encoded SDR RGB; alpha does not enter the metric.

```sh
python3 Tools/Screenshots/compare.py --selftest
python3 Tools/Screenshots/compare.py --parent /absolute/parent --candidate /absolute/candidate \
  --output /absolute/evidence/strict.json
python3 Tools/Screenshots/compare.py --parent /absolute/parent --candidate /absolute/candidate \
  --profile vendor-quantization-v1 --output /absolute/evidence/vendor-quantization-v1.json
```

The output path must be new. Each report retains the image SHA-256 hashes, comparator hash,
requested profile, per-image applied profile and thresholds. `differingPixels` always counts
nonzero differences; `thresholdDifferingPixels` counts differences above the applied tolerance.
`strictPass` retains the original gate result even when the optional profile is selected.
A complete report returns exit code zero only if every image passes its applied profile.

Without `--sequence`, the comparator reads the fifteen fixed cases and their reconstruction modes
from [reference.json](../../Tools/Screenshots/reference.json). It applies the optional rule only to
cases whose reference mode is `metalfx`; Native TAA and Off keep the strict rule. Names alone do not
select a profile. Keep the original strict report alongside any optional-profile result.

Add `--sequence` for exactly three paired TemporalLab frames. This path checks matching v2
manifests, settings and per-frame state and rejects vendor fallback. The manifest reconstruction
mode selects the per-image profile; Native/Raw/Off retain strict comparison.

## Compare visibility and submission modes

Culling and indirect submission are the defaults. Screenshot and sequence commands accept
`--visibility cull|off` and `--submission direct|indirect|batched`, so replay each frozen case with
only the tested switch changed. Preserve its scene, camera track, frame count, reconstruction,
scale, dimensions and other settings. Keep `reference.json` and the strict hash runner unchanged.

```sh
xmake run App --scene temporal-lab --frames 32 --visibility cull --submission indirect \
  --screenshot /absolute/cull-indirect.bmp
xmake run App --scene temporal-lab --frames 32 --visibility off --submission indirect \
  --screenshot /absolute/off-indirect.bmp
cmp /absolute/cull-indirect.bmp /absolute/off-indirect.bmp
```

For the [CPU visibility/indirect verification](https://github.com/AmanThuL/Luminex/issues/125),
culled versus unculled and indirect versus direct require exact bytes in all fifteen cases; a
passing tolerant comparison does not satisfy those gates. Compare matching BMP bytes/hashes and
retain each result. Batched versus direct uses `strict`, because sorting can change depth ties.
Parent versus candidate retains strict results and the explicitly scoped MetalFX profile; Native
TAA sequence frames retain strict comparison. The milestone record owns outcomes and pending
review. Commands here do not claim a passing matrix or owner acceptance.

The [first-principles reassessment](https://github.com/AmanThuL/Luminex/issues/125) preserves that
failure: exact pre-temporal fixtures passed, but a separately frozen empirical-range experiment
failed its independent holdout. Its [verifier procedure](visibility-image-validation.md) remains
experimental and does not supersede the original gate.

For additional workload inspection, `--scene visibility-lab --lab-instances 1024` uses a deterministic
grid and camera rail. N includes boundary probes; the lab is additional coverage and does not
replace any case in the fixed fifteen-image matrix. Image parity and timing are separate checks;
see [measurement scopes](gpu-debugging.md#measure-visibility-and-submission).

## Optional vendor quantization profile

`vendor-quantization-v1` requires all three conditions independently for each MetalFX image:

| Metric | Inclusive limit |
|---|---:|
| Pixels with maximum RGB channel difference >1 | 1% |
| Pixels with maximum RGB channel difference >8 | 0.05% |
| Mean absolute RGB difference over all pixels and channels | 0.1 code value |

One code value is one storage quantization step. The first condition tolerates that step while
retaining the original area budget for larger differences. The third condition prevents a
whole-image one-step brightness change from passing solely because of the pixel tolerance.
Its 0.1 budget means a tenth of a code value averaged across all RGB samples. These are explicit
engineering tolerances, not Apple-specified limits or a calibrated guarantee of perceptual equality.
The profile is opt-in and does not supersede a milestone's recorded acceptance criteria.
The owner accepted it for the frozen [M7.1 comparison](https://github.com/AmanThuL/Luminex/issues/124);
that scoped acceptance does not set the gate for later milestones.

Self-tests pin inclusive area/mean boundaries and verify that full-image +1/+4 code-value changes,
a one-pixel shift and a 32×32 high-contrast bad block fail. A small local defect can still fit the
area budget, and low-amplitude flicker requires sequence inspection. This comparison complements
motion, reset, exposure, ABI and GPU validation; it cannot establish their correctness alone.

## Why a temporal result can differ after current inputs converge

MetalFX combines current jittered color, depth and motion with retained prior output. Motion
locates previous samples, depth informs foreground/disocclusion handling, and jitter varies sample
positions. Earlier input differences can therefore remain in history even when a later frame's
inputs match. This is a state-dependence explanation, not a claim that MetalFX is random or that
all output differences are harmless. See Apple's
[temporal upscaling walkthrough](https://developer.apple.com/videos/play/wwdc2022/10103/).

Exposure and reset also belong to that input contract. Apple documents an exposure texture that
multiplies input color, and recommends resetting history on camera cuts or extreme camera motion.
Incorrect motion, jitter, exposure or reset can cause real reconstruction defects. Preserve paired
input/sequence evidence when diagnosing differences; do not infer their cause solely from final
8-bit images. See [exposureTexture](https://developer.apple.com/documentation/metalfx/mtlfxtemporalscalerbase/exposuretexture)
and [Bring your game to Mac, Part 3](https://developer.apple.com/videos/play/wwdc2023/10125/).

## GPU classification comparisons

Under each submission layout, the GPU/CPU fifteen-image matrix requires exact BMP SHA-256
equality. Sequence/state/argument equality is a separate gate. CPU default versus parent keeps
the previously accepted strict and scoped vendor criteria; no new tolerance follows from GPU
classification. Retain each failed image with its measured differences. The
[GPU visibility guide](gpu-visibility.md) explains diagnostic mode, overflow and final-frame drains.

## Local-light comparisons

Use the same binary and authored frame for `--local-lights direct` versus `clustered`, and retain
Direct/Direct repeats beside every cell. LightLab's `--lab-lights` and `--lab-light-pile`, and
Sponza's authored-light enable state (`--local-light-rig on`, now default), must match. With
`--temporal off` and scale 1, the local-light agreement gate is exact BMP SHA-256 equality; temporal
cells report differing pixels, >8/255
pixels, max/mean delta and LDR-FLIP beside null controls without a new acceptance threshold.
This scoped requirement is separate from the parent/candidate fifteen-cell zero-light matrix
and its inherited profile. The original Off/Direct/Clustered zero-live exact gate remains 11/15 FAIL.
The [follow-up](https://github.com/AmanThuL/Luminex/issues/128) proposes exact causal
invariants plus separately reported temporal repeatability; controlled results are pending. This
proposal does not replace the original exact requirement before disposition. Preserve failures and controls independently; a temporal difference cannot explain
away a list-oracle failure. Clustered is now the default after the lossless-list and scoped
exact-image gates passed; Direct remains the reference. The [default decision](https://github.com/AmanThuL/Luminex/issues/128)
records that correctness scope separately from other families, performance and owner acceptance.

For current Sponza zero-enabled controls, use `--local-light-rig off`; `--local-lights off` alone
leaves 16 enabled identities. Disabled IDs/rows remain allocated. The new 120-second tour changes
the initial camera, so historical comparisons must explicitly restore the frozen camera/content
or use the frozen binaries. Preserve old evidence separately from follow-up captures.

`--light-view missed --local-lights clustered --light-check` captures each frame's own range/cone
reach oracle: red is an absent reaching light in an untruncated froxel, yellow is expected loss in
a truncated froxel, and black means no missing contribution. It loads the actual render-depth
pixel and reconstructs position under that frame's jittered projection, independent of temporal
history; it does not compare shaded colours or evaluate N.L. Sky and a valid clean run are black.
The Count palette and Overflow overlay are inspection aids, not shaded image-agreement inputs.
Use [the raw diagnostic hook](gpu-debugging.md#inspect-local-lighting) to retain exact CPU/GPU list
records alongside manifests. Formal results belong in [M7.5 validation](https://github.com/AmanThuL/Luminex/issues/128);
development smoke and a black single frame do not substitute for the complete rail matrix.

Audit the native Missed PNG sequence with:

```sh
python3 Tools/Lighting/missed_oracle.py --input /absolute/missed-sequence --out /absolute/new-oracle.json
python3 Tools/Lighting/missed_oracle.py --selftest
```

The auditor counts exact black/red/yellow/other pixels and checks complete native manifests,
ordered consecutive simulation frames, readable images and opaque RGB/RGBA pixels. Red is a
renderer failure; yellow also fails a lossless run. `--allow-yellow` permits yellow only for an
intentional overflow fixture. Unexpected colours, transparency, malformed files or missing frames
are harness failures; both failure classes remain in the report. Output must be new. Exit codes
are 0 for pass, 1 for renderer failure and 2 for incomplete/malformed evidence.

Capture manifest v3 and measurement schema 5 add loaded document path/hash provenance (older versions remain readable). Schema 5 joins retired lighting to each
sample and reports `lightingGpuMs` apart from scene shading; see the [paired local/zero cost
commands](gpu-debugging.md#measure-local-light-costs). Checks and views under `--measure` require
`--unscored`, as does enabled validation/capture instrumentation. Pixel agreement, list coverage
and cost retain separate records and conclusions.
