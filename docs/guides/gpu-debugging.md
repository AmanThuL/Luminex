# GPU Debugging

**Status**: Implemented

Use a capture for wrong rendered output, a timing trace for performance, and a render-graph dump for frame declarations. All three depend on meaningful GPU object and pass labels.

Choose a catalog scene with File > Open Scene. Hierarchy searches and selects scene lights and objects; its count includes disabled lights, and filtering retains selection. View > Editor Camera
selects the camera in Inspector. Window > Rendering opens eight topics: Reconstruction, Resolution, Visibility, Occlusion, Submission, Lighting, Display and Scene tables. Environment Inspector owns saved Exposure/Bloom/Shadows; see [scene documents](scene-documents.md).
Each topic puts controls before readings and collapsed Diagnostics; timing Details opens Performance. Inspector headers show a leading enabled box, subject, kind, a read-only Static label and box where mobility applies, and scoped Reset. Property grids stack only below 260 base UI
points; a vector puts its X/Y/Z or R/G/B fields on the label's row when three fit and stacks them otherwise; space for an edit mark is always reserved, so editing never switches the layout. Object Position, Rotation and Scale tooltips give world space and XYZ degrees. Hover controls for help, including disabled reasons. Display diagnostics describe the SDR output/UI domains, framebuffer scale, target extent and 1:1
mapping. Resize may briefly stretch the prior image during debounce. PNG preserves display/frame metadata; BMP remains available for historical parity.

## Editor playback

Use the in-window toolbar for Play/Pause, Stop, Step, time and rail following. Playback, graph
freeze and metric freeze are independent. See [playback and recovery](editor-workspace.md#editor-playback).

## Restore editor settings

Inspector and Rendering resets affect the named group; Environment resets to the loaded or saved
scene look. See the [reset scopes and defaults](editor-workspace.md#restore-editor-settings).

## Dump the compiled frame

```bash
LMX_GRAPH_DUMP=/tmp/luminex-frame.txt xmake run App
```

The path must be absolute. The first frame the run compiles is written and no later one is, so the
file is the same whether the run lasted one frame or ten thousand. It lists the imported resources,
the declared sinks, each scheduled pass with its uses in schedule order, each culled pass with the reason it was dropped, and the barriers the graph derived. It carries no GPU timing and no
driver-reported value, so it answers "was this pass declared, ordered, and kept?" rather than "how long did it take", which is the timing trace's question.

A pass listed under `culled` never ran; its reason explains why. Window > Render Graph opens the detached graph window. It publishes one owned frame with exact matched timings at 4 Hz; first data and
Resume publish immediately. Later topology and timing changes wait for publication. Freeze keeps that frame through scene switches. Missing matched timing is N/A. Frozen or stale data is labeled;
stale means no new retired frame for one second.

The header has Freeze/Resume, Fit Graph, Fit Selection and 1:1. More holds Reset layout, Columns (0 means no wrap) and Dump frame. Double-click a stage to expand it; double-click a scene-import bundle
to see its individual pins, or an expanded imported pin to collapse them. Hover the bundle for exact resource identities. Physical temporal slots preserve unchanged selection and navigation; Details
retains the exact displayed frame's physical resources and memory totals. Dump writes the displayed record, including a frozen one, to `graph-dump-frame-<id>.txt` beside the binary. The notice reports
the path or write failure, with Copy path/Reveal. This dump contains graph declarations; GPU timings remain in the diagnostic views and timing traces.

## Console and editor selection diagnostics

Window > Console opens the bounded read-only log viewer. It shares the bottom dock with the compact Performance tab; Rendering shares Inspector's dock. Inspector and Console are the default active
tabs. Detailed Performance and Render Graph are detached, closed by default. Window toggles each surface separately. Schema 6 saves nine visibilities, UI scale, appearance and density alongside docking and window bounds; schema 5 restores with Session hidden.
Schema 4 restores without rebuilding using Auto/Comfortable; schema 3 keeps six visibilities, scale and detached bounds and rebuilds main docks once with the new tabs. Schema 2 keeps valid scale
and rebuilds defaults; unknown schemas use defaults. Reset Default Layout preserves scale, appearance and density, closes both detached windows and resets Performance's next-open bounds.
See [workspace recovery](editor-workspace.md#workspace-recovery) for persistence and Gallery behavior.

Console retains 2,000 messages / 2 MiB, truncating payloads at 16 KiB on a UTF-8 boundary. UTC time and severity accompany each entry. The T/D/I/W/E/C chips count each retained severity and select
that level and above; search is a case-insensitive substring filter. Scroll up to hold the displayed rows while logging continues. Return to the bottom or click `↓ N new` to resume; the chip stays
visible even at zero. More > Clear empties messages/counters while keeping filters and freeze state; new arrivals then count from Clear. More > Copy visible copies matching displayed messages,
including when frozen. Nonzero eviction/truncation counts print below the header; full statistics are in search help. Header counts may trail newly displayed rows by one frame. Search executes no commands.

The selection outline follows visible geometry, including depth occlusion and masked cutouts. Foreground occlusion cuts never become silhouette edges; border endpoints are depth-tested. App adds
`lmx.pass.selection.coverage`, `lmx.pass.selection.visibility` and `lmx.pass.selection.outline` to a separate SDR target. Their costs appear in graph/timing records; scene targets and temporal history
stay unchanged. Offscreen screenshots/sequences omit these editor cues. See the [UX1 design](https://github.com/AmanThuL/Luminex/issues/165) and [acceptance record](https://github.com/AmanThuL/Luminex/issues/165).

View > Gizmo chooses viewport transform tools; [transform tools](editor-workspace.md#transform-tools)
explains Q/W/E/R/Y/X, mobility, local scale axes and drag cancellation. The tools draw in editor UI,
so headless screenshots/sequences and Session capture children omit them. Native GPU traces can include the UI pass: inspect scene and UI encoders separately before claiming scene-encoder
isolation. [Gizmo validation](https://github.com/AmanThuL/Luminex/issues/204) preserves original failures, passing screenshot pairs and incomplete native drag/scene-encoder verification.

## Capture and inspect a frame

For an interactive capture, launch with `MTL_CAPTURE_ENABLED=1`, then use Debug > Capture Next GPU Frame or C outside text entry, popups and RMB look. Both share one pending/result state. Startup
without capture support explains how to enable it; changing the environment requires a relaunch. A success notice shows the output path and Copy path/Reveal for six seconds. On failure, read the
reason, correct the path or process capability and retry. Graph/metric freeze do not pause the rendered scene; pause the scene transport separately when a stable pose is needed.

```bash
MTL_CAPTURE_ENABLED=1 \
LMX_CAPTURE_AT_FRAME=30 \
LMX_MAX_FRAMES=40 \
LMX_CAPTURE_PATH=/tmp/luminex-frame.gputrace \
xmake run -P . App
```

`LMX_CAPTURE_PATH` must be absolute. Capture intent waits for a successful drawable acquire;
only a successful capture is ended, after its submitted frame fence. Inspect the `.gputrace` in
Xcode for command order, resource contents and bindings. The recipes below follow the full frame
of the [frame walkthrough](../architecture/frame-pipeline.md).

The adjacent `.schema.json` uses schema version 2: scene/camera context, genuine Luminex owner
resource metadata, registered `uniformStructs`, and `frameRoots` containing a root name plus
`Addr` lo/hi. It has no slot/page or `frameDataUploads` channel. Owner metadata describes creation;
use actual command state when diagnosing synchronization. See the
[GPU ownership layer](../architecture/engine.md) for registration and lifetimes.

```bash
python3 Tools/GpuDebug/gputrace_dump.py /tmp/luminex-frame.gputrace --out /tmp/luminex-frame-dump
```

The trace records every buffer's GPU address, length and label, so the decoder finds the buffer
holding each root's `Addr` (usually a `rojorhi.frameArena.page`) and decodes the root's named
struct from the bytes the GPU saw. `uniforms.json` lists root values, naming each `Addr` field by
the root or labelled buffer and offset it points to (`0` when unused); `manifest.json`'s
`frameRoots` counts roots by name with each undecoded root's reason. Schema-1 sidecars are rejected.

Escalate in this order:

1. Confirm scene, camera, settings and capture frame; distinguish a disabled stage from missing work.
2. Inspect the decoded roots, their registered layouts and owner metadata.
3. Inspect inputs/outputs in Xcode, beginning at the earliest incorrect resource.
4. Reproduce with Metal validation; Debug `--rhi-validation` enables the RHI tracker separately.
5. Add a narrow diagnostic if the trace cannot establish command order or state.

Shaders use module-owned bindings, roots/Addr and view indices; no consumer binding slot
exists. Graph reads alone do not register shader accesses with the tracker;
nested arena data without exposed handles and opaque adapter texture-ID reads are not fully
tracked. A clean tracker run complements physical-state tests and native inspection.

Keep captures and dump directories outside the repository. A postmortem records only the durable symptom, evidence, root cause, correction, and prevention.

## Inspect vendor temporal reconstruction

`--temporal metalfx` opts into the capability-selected scaler. In Rendering > Reconstruction, compare the requested algorithm with the effective summary and fallback reason. Temporal inputs off
retains that request while execution is Off at scale 1. Resolution shows GPU budget when dynamic resolution is enabled; disable it for a controlled fixed-scale capture. Its Details opens Performance,
whose metric details separate the latest compatible retired GPU sum from the last observed controller input. Reconstruction Diagnostics retains reset/frame provenance, vendor generation and supported
scales; Jitter and Reset history are controls above it. View > Debug View groups temporal, lighting and HZB views and explains unavailable choices. The viewport legend title also switches views, HZB
has a mip stepper, and Close returns to Final. Settings that invalidate a view return to Final with a notice. Choose Native TAA for rejection, blend weight and accumulation age; device reconstruction
cannot provide those native-only diagnostics. Native TAA remains the default. For a windowed TemporalLab capture with dynamic resolution:

```bash
MTL_DEBUG_LAYER=1 MTL_CAPTURE_ENABLED=1 \
LMX_CAPTURE_AT_FRAME=30 LMX_MAX_FRAMES=40 \
LMX_DYNAMIC_RESOLUTION_BUDGET_MS=8 \
LMX_GRAPH_DUMP=/tmp/luminex-vendor-frame.txt \
LMX_CAPTURE_PATH=/tmp/luminex-vendor.gputrace \
xmake run App --scene temporal-lab --temporal metalfx

python3 Tools/GpuDebug/gputrace_dump.py \
  /tmp/luminex-vendor.gputrace --out /tmp/luminex-vendor-dump
```

The graph contains `lmx.pass.temporal.vendor.pack` (compute) followed by `lmx.pass.temporal.vendor` (external), with no native resolve, upscale or commit. The first-frame
graph dump can have a different content extent from the later capture if the controller moved it.
Find `lmx.render.vendorMotion`, `lmx.render.vendorReactive` and `lmx.render.vendorExposure` beside
scene color, current depth and the output color-history slot. The exposure texel is **reciprocal
applied exposure**; zero packed motion with reactive 1 represents the invalid-motion sentinel.

The vendor pass's command-buffer groups name the pass and `lmx.temporal.vendor.scaler MetalFX Temporal`; its owned fence has a `.handoff` suffix. These labels identify the opaque algorithm;
the current automated dump does not recover MetalFX's private encoder names. There is no public scaler label property. CPU-readable outputs additionally show `.privateOutput`
and `.outputCopy`; that copy belongs to the external pass's GPU timing. Graph dumps describe the
declared external operation, not the vendor's private encoders. Use Xcode to inspect opaque encoder ordering or fence state when the decoded manifest cannot establish them.

The dump tool currently cannot decode the HDR, motion or reactive formats or recover packed transients from placement-heap contents; its anomaly checks read the SDR
`lmx.render.displayColor` and reversed depth, where every depth target clears to 0. Preserve these findings with the capture; they are distinct from runtime Metal validation and do not establish a reconstruction failure.

Motion, reprojection error and reprojected history are engine diagnostics. The latter adds `lmx.pass.temporal.reprojectedHistory` under vendor mode; rejection, blend weight and per-pixel
history age are native-only. CLI combinations of those views with `--temporal metalfx` are usage
errors. `--temporal-view reprojected` is valid; its output is a corrected engine-history diagnostic, not a view into MetalFX's private history.

Run the frozen vendor scenarios with `MTL_DEBUG_LAYER=1 xmake test Tests/gpu` as part of GPU
validation, or build Tests and run `./Tests "[gpu][temporal][vendor]"` from its build directory.
Record the printed static, motion and exposure metrics separately from native parity evidence.

## Collect encoder timings

```bash
python3 Tools/GpuDebug/profile.py --help
```

The profiler wraps Instruments export and reports encoder-granularity intervals. Record device, OS,
build mode, resolution, validation state, scene, sample count, and cold/warm classification with any
performance claim. A missing optimized-away empty encoder is not a zero-duration measurement.

## Inspect local lighting

`--local-lights off|direct|clustered` selects one shared point/spot shading loop; Clustered is the default and Direct remains the reference. The [default decision](https://github.com/AmanThuL/Luminex/issues/128) follows passed lossless-list/scoped exact-image gates, independently of cost and remaining obligations. Local lights are unshadowed and affect opaque/masked surfaces. Zero-enabled frames import no light table and declare no light-list/debug pass, even with retained disabled rows. Zero-enabled mode-only edits preserve temporal history; content/live-mode changes still reset it. The [follow-up](https://github.com/AmanThuL/Luminex/issues/128) separates these causal invariants from pending temporal repeatability diagnosis and preserves the original F5 failure. Rendering > Lighting publishes requested/effective mode and retired counters at 250 ms; capacities, list memory and frame IDs are in Diagnostics. Details opens Performance for
pass costs. Overflow/check warnings update immediately. LightLab accepts `--lab-lights 1..4096` (default 256) and `--lab-light-pile P` (default 0), with total ≤4096. Its 12-second rail and authored light orbits repeat deterministically with 0.25 m whole-orbit material-field clearance. Sponza authors 16 stationary Movable point/spot lights and a 120-second two-level corridor/atrium tour. Its `--local-light-rig on|off` defaults on; explicit off disables the group, retaining identities and allocated rows. Both scene restrictions apply in every run mode. Hierarchy > Local lights uses clipped rows and full LightId selection. The Inspector header enables/disables the selected light without deleting its edits or orbit. Disabled lights remain editable and consume identity capacity; Enabled lights reports only contributors. Inspector edits position, sRGB color, relative intensity, range and spot direction/cones; stale IDs are rejected. Rendering has
no rig toggle; Lighting Reset restores mode/diagnostics and clears the bounded pile before table preparation, preserving individual light edits. Pause retains manual generated-light orbit positions; later playback samples replace them. Authored Static/animated light poses use shared locks, while non-pose edits remain available. Shared punctual specular filtering broadens the normal footprint; authored roughness, directional light and IBL stay unchanged.

```sh
xmake run App --scene light-lab --lab-lights 256 --local-lights clustered --light-check
xmake run App --scene sponza --local-light-rig on --local-lights clustered --light-view count
LMX_LIGHT_CHECK_DUMP=/absolute/new-check.bin xmake run App --scene light-lab --local-lights clustered --light-check --light-view missed --capture-sequence /absolute/new-missed --frames 32
```

`--light-check` compares retired GPU grids, ascending index lists and all counters with a CPU mirror captured at declaration. Counter/check failures fail screenshot/sequence completion. `--light-view count|overflow|missed` requires Clustered, conflicts with non-off temporal/HZB views, and selects a post-display output without changing temporal history. Both checking and non-off light views require `--unscored` with `--measure`.
Count uses 0 black, 1–4 blue, 5–16 green, 17–64 yellow and 65–128 red. Overflow paints truncated froxels magenta over 25% display brightness. Missed paints pure red when a reaching light is absent from an untruncated list, yellow when absent from a truncated list, otherwise black; sky is black. It tests range/cone reach without the surface normal. Pure-black missed captures are valid, so that mode bypasses the ordinary flat-image rejection.
`LMX_LIGHT_CHECK_DUMP` is a screenshot/sequence evidence hook requiring `--light-check` and a new nonempty path. It writes a versioned little-endian header plus each live clustered frame's ID, extents, row count, capacities, CPU/GPU grids, index prefixes and counters; flush/close failures fail the run. Zero-live frames have no list record. The sequence manifest separately retains actual frame/extents and lighting status. `LMX_DYNAMIC_RESOLUTION_BUDGET_MS` also works in screenshot/sequence runs when temporal is enabled, recording controller-selected extents; use fixed scale for image pairs.
`python3 Tools/Lighting/missed_oracle.py --input /absolute/new-missed --out /absolute/new-oracle.json` audits the native Missed PNG sequence and manifest; `--allow-yellow` is only for intentional overflow fixtures. Its `--selftest` runs without a GPU. The independent [lighting validation record](https://github.com/AmanThuL/Luminex/issues/128) separates development checks, formal family results, the default decision and actual capture/editor evidence. A debug image or unit pass alone does not establish those gates.

## Measure visibility and submission

Rendering > Visibility owns culling/classification; Submission selects direct/indirect/batched and shows work readings, with memory/frame facts in Diagnostics and timing Details in Performance.
Defaults remain CPU classification, culling and indirect submission. Counts retain scene and unculled shadow candidates, visible/rejected/bypass reasons, issued commands, payload bytes and CPU
classify/prepare time in Performance metric details. Hierarchy dims frustum-rejected names without disabling selection; hover status and Inspector bounds use the same retained frame; rejected
selection has no outline. Invalid bounds/transforms bypass conservatively. The graph imports `lmx.draw.rows` and `lmx.draw.args` with scene/shadow reads; the default CPU path uploads them, while GPU
classification declares compute writes. Indirect issues one command per visible object; batched groups shared pipeline/material/mesh runs.

Every run mode accepts `--visibility cull|off` and `--submission direct|indirect|batched`. GPU classification, previous-frame occlusion, retired counters and measurement schema 5: [GPU visibility guide](gpu-visibility.md).
VisibilityLab adds `--lab-instances 1..1048576` (default 4096, total including boundary probes);
that option requires `--scene visibility-lab`. Its seeded grid and 12-second camera rail are fixed.

```sh
xmake run App --scene visibility-lab --lab-instances 1024 --visibility cull --submission indirect
xmake run App --scene visibility-lab --measure /absolute/new-run.json --warmup 32 --frames 256
python3 Tools/Bench/visibility_paired.py --binary /absolute/frozen/App --out /absolute/new-evidence
```

Omit `--windowed` for maximized editor validation. The docked Performance tab shows frame/GPU time, a frame-interval sparkline and the three costliest stages from the same snapshot as the detached
window. Details opens/focuses its Live tab. Live groups pass rows by stage; expand a stage for its members, or use More > Individual pass rows to sort every pass by Min, Max or Samples too. Click
Average or Latest for cost order, or `#` for schedule order. Freeze holds both surfaces; More > Clear history empties even a frozen snapshot, and Resume waits for new samples. Waiting/frozen/stale
states remain visible; stale means no new retired sample for one second.
Average uses each pass's rolling window of up to 60 retired frames; Latest is its newest retired sample, and a stage adds its members. The timed-pass sum excludes presentation, driver and untimed GPU work.

Window > Performance opens the detailed window. Its Measure tab retains Warmup, Frames, Start/Stop, results and Export. Start runs deterministic W/N; closing the window leaves the run active.
Completion or Stop restores preview state and retains results without reopening the window. Editor reports remain interactive/unscored. Stop playback and disable dynamic resolution first. CLI behavior
is unchanged: `--measure` conflicts with screenshot/sequence output; `--measure-camera initial|track` chooses authored camera or rail. Scored headless output refuses validation/capture
instrumentation; `--unscored` permits an explicitly unscored run.

Both front ends wait for GPU retirement after each submitted frame because RHI exposes only the
newest retired timing set. Editor still renders and presents each frame; measurement pacing reduces
overlap. JSON discloses `serialized-retirement`, joins every sample by frame ID, records actual
extents/reconstruction and executable/shader/environment provenance, and separates beginFrame wait
from encode time. The post-submit retirement wait is excluded; these are not realtime throughput measurements. Timed GPU sums exclude presentation, driver and untimed work. `frameGpuMs`, additive to schema 5, is the retired `lmx.frame` scope: it includes work outside pass scopes (Metal kernel encoders of counted draws) and overlap between passes, so it can move when `gpuSumMs` does not; frozen v1 reports omit it.

The paired driver uses fresh processes, alternating AB/BA, 12 pairs, W32/N256 and a seeded 10,000-draw
95% bootstrap interval. Cull/off, indirect/direct and batched/direct cover lab N1024/16384/65536,
Sponza, San Miguel and TemporalLab; Sponza/San Miguel use initial cameras, the labs their rails.
Failures remain in the output directory; no adoption rule is applied. Use `--selftest` for protocol checks.
With `--parent`, the binary controls `binary-direct`, `binary-indirect` and `binary-batched` (the default) classify on the CPU; `binary-indirect-gpu` and `binary-batched-gpu` classify on the GPU and are selected with `--controls`. `regressions` lists `encodeMs`, and `frameGpuMs` where both binaries report it, when the paired 95% interval lies wholly on the slower side. Against a parent without `frameGpuMs` (frozen v1) the candidate's medians are kept as reported, not rated; `lighting_paired.py` and `parent_paired.py` treat it the same way, and `parent_paired.py` lists it as `candidate-only` beside each scene's `sceneCommands`/`shadowCommands` medians.

## Measure local-light costs

Measurement JSON schema 5 retains the frozen local-light mode/rig/lab/check/view plan and a `lighting` observation joined to every sample's device frame, including Off, Direct and zero-live frames. It records requested/effective mode, live count, scene generation, retired counters, list bytes and mismatch counts. `lighting.listBytes` is the assigned index prefix ×4; `lighting.allocatedListBytes` covers three paced index buffers and may remain allocated after a mode switch. The sample's outer list-memory fields continue to describe visibility submission.
`lightingGpuMs` sums only exact-frame `lmx.pass.light.*` timings, including a selected debug pass in an unscored run; punctual shading itself remains in `sceneGpuMs`. Off/Direct/zero-live frames have zero light-list cost, not zero shading cost. The full timed-pass sum includes both scopes. Missing retirement, mismatched frame/context, inconsistent counters or failed checks invalidate the run; completion waits for the final drain.

```sh
python3 Tools/Bench/lighting_paired.py --binary /absolute/frozen/candidate/App --control local --out /absolute/new-local-costs
python3 Tools/Bench/lighting_paired.py --binary /absolute/frozen/candidate/App --control zero --parent /absolute/frozen/parent/App --out /absolute/new-zero-costs
python3 Tools/Bench/lighting_paired.py --selftest
python3 Tools/Bench/parent_paired.py --parent /absolute/frozen/parent/App --binary /absolute/frozen/candidate/App --out /absolute/new-parent-costs
```

Local control covers LightLab 64/256/1024/4096 with rail motion and Sponza with its rig. Zero control covers the six frozen visibility workloads, using the schema-3 parent and schema-4 candidate with local lighting Off and explicit Sponza rig off. Current Sponza off retains authored allocation and uses a changed camera; preserve the frozen binaries for historical costs. Both fix Native TAA, 1280×720, scale 1, W32/N256, twelve fresh-process AB/BA pairs and 10,000 bootstrap resamples with seed `0x4C4D5836`. `--workloads` selects a subset, which is not the complete inventory. Keep each binary beside its shaders; output must be new. Receipts and raw JSON retain failed attempts; provenance is checked and costs never choose a default. Run without concurrent builds/tests/GPU work; these serialized-retirement timings do not measure throughput. Select `--parent-schema 5` for a schema-5 parent. `parent_paired.py` runs each of Sponza, MaterialLab, TemporalLab, LightLab and VisibilityLab with only `--scene`, W32/N256 on a parent and a candidate App under the same protocol, requires complete schema-5 reports with equal plans and documents, and flags a regression on `encodeMs`, `gpuSumMs` or any shared `*GpuMs` stage when the candidate's paired median is more than 5% slower and the 95% interval excludes 5%. `--parent-env KEY=VALUE` sets a variable for parent processes only (unscored runs). Scored runs refuse every `DYLD_` variable, and the frozen v1 App has no `LC_RPATH` for its `@rpath` SDL3, so scored comparisons use a copy beside the frozen tree: `cp -p` the App, `install_name_tool -add_rpath @executable_path`, `codesign --force -s -`, and symlink `libSDL3.0.dylib`, `Shaders`, `Fonts`, `Icons` and `Assets` next to it; record both App hashes, the `otool -l` diff (one `LC_RPATH` plus the signature) and the shader hashes in a README beside the copy.
Scored headless measurement refuses enabled Metal/DYLD/capture instrumentation, including `LMX_LIGHT_CHECK_DUMP`, and requires complete binary/shader provenance. `--light-check` or a non-off `--light-view` requires `--unscored` under `--measure`; the paired driver also accepts `--unscored` for instrumented diagnostics. Editor measurements are always interactive/unscored, disable Hierarchy/Inspector edits and freeze the first declared enabled population; starting with disabled lights is valid. Neither the unscored option nor a timing result relaxes correctness checks.

## Automated tool tests

```bash
python3 -m unittest discover -s Tools/GpuDebug/tests -v
```

These tests validate the parsers and report generation without a GPU capture session; hosted CI runs them in the policy job.

## Parity checks

M5 added histogram auto-exposure and bloom as passes declared every frame; dead-pass culling keeps
only the features that are enabled. With both features off, `--screenshot` output must stay byte-identical to what the pre-M5 tip rendered.
There is no golden-image automation for this. The procedure below, re-run by hand, is the accepted mechanism. Auto-exposure is off by default already; bloom is not, so disabling it needs
`LMX_SCREENSHOT_NO_BLOOM=1` (`Source/App/Headless/Screenshot.cpp`), an undocumented-to-users env var that exists solely for this check.

Build the baseline from the commit before the change under test (substitute the actual parent commit), then the tip, capturing all three scenes both times:

```bash
git worktree add /tmp/lmx-baseline <baseline-commit>
cd /tmp/lmx-baseline && git submodule update --init && xmake setup -P . && xmake -P .
for scene in sponza material-lab temporal-lab; do
  LMX_SCREENSHOT_NO_BLOOM=1 xmake run -P . App --scene "$scene" \
    --screenshot "/tmp/lmx-baseline-$scene.bmp"
done

cd <worktree-under-test> && xmake -P .
for scene in sponza material-lab temporal-lab; do
  LMX_SCREENSHOT_NO_BLOOM=1 xmake run -P . App --scene "$scene" \
    --screenshot "/tmp/lmx-tip-$scene.bmp"
done

for scene in sponza material-lab temporal-lab; do
  cmp "/tmp/lmx-baseline-$scene.bmp" "/tmp/lmx-tip-$scene.bmp" && echo "$scene: IDENTICAL"
done
```

`cmp` exits non-zero and names the first differing byte offset on any mismatch, so silence-implies-
identical does not apply: check that all three scenes actually printed `IDENTICAL`. Bloom's own
effect is checked the opposite way: capture once more without `LMX_SCREENSHOT_NO_BLOOM` and confirm
the file differs from the bloom-off capture (`cmp` reports a byte offset) and opens as a plausible image (no full-screen white, no NaN speckle) rather than asserting a specific diff.

### Editor UI scale

View > UI Scale adjusts fonts and controls together; toolbar percentage/Cmd+0 resets to 100%.
See [scale and fonts](editor-workspace.md#editor-ui-scale) for presets, shortcut suppression, Geist resources and font recovery.

### Editor appearance and density

View > Appearance selects Auto (system), Light or Dark; View > Density selects Comfortable or
Compact. Both persist in workspace schema 6. See [appearance and density](editor-workspace.md#appearance-and-density) for CLI override scope, native chrome, Reduce Motion and recovery.

### Session evidence

[Agent Session](agent-session.md) documents approved measure/GPU/graph/headless jobs and Export.
GPU capture needs the same startup capability; graph dump uses the displayed frozen/live frame.
Headless children require the clean loaded pair and use effective settings and current lab overrides,
with temporal-off scale 1. One job runs at a time; Stop cancels session work. Output names stay in
the build-local session directory; failed spawn logs are retained. GPU certification hashes each
regular trace payload and schema sidecar; sequence certification hashes the manifest and log.
Hash failures are explicit. Export retains the held Console search/severity view with Operator and Agent selected; its actual-write result appears after the write and in the next Export.
