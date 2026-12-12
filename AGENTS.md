# Luminex
Metal 4-first rendering playground / portfolio (macOS 26+, Apple Silicon), with a thin RHI and
one backend. Direction: graph-scheduled GPU-driven hybrid rendering with shared scene/material/
light/temporal semantics, visible quality and reproducible evidence. Future direction, tracks, order
and dependencies live only in `docs/roadmap.md` and its linked parts under `docs/roadmap/`; each
milestone's slice boundaries (outcome, deliverables, exit gate, deferrals) live in its board issues.
## Golden sources
- Founding design: `docs/decisions/0000-founding-design.md` (D1–D10 binding). Architecture: `docs/architecture/overview.md` indexes its seven subsystem pages (`core.md`, `engine.md`, `render-graph.md`, `render-passes.md`, `shaders.md`, `app.md`, `rojorhi.md`) and the frame walkthrough `docs/architecture/frame-pipeline.md`; guides: `docs/guides/gpu-debugging.md` · `docs/guides/temporal-comparison.md` · `docs/guides/screenshot-comparison.md` · `docs/guides/scene-documents.md`
- ADRs: `docs/decisions/` · Conventions: `docs/conventions/` · Roadmap: `docs/roadmap.md` · Evidence storage/recovery: `docs/guides/evidence-archive.md`
- Design and planning live on the board: a brainstormed design is the epic issue's body (one too long
  for it becomes a linked sub-issue labeled `design`); an executor plan is the slice's task sub-issues, with
  the plan overview in the epic body.
- Roadmap parts (direction and track pages; status lives on the board): `docs/roadmap/rendering-foundations.md` (M4–M6.5 and gate B), `docs/roadmap/gpu-driven-hybrid-rendering.md` (M7, M8, M10, M11 and independent research), `docs/roadmap/cluster-geometry.md` (G1–G3; replaced M9 on 2026-10-01 after `docs/research/2026-10-01-geometry-direction-review.md`), `docs/roadmap/codebase-module-boundaries.md` (contract and R1) with `codebase-restructuring.md` (R2–R4) and `codebase-rojorhi-port.md` (R5), `docs/roadmap/editor-experience.md` (UX1–UX6), `docs/roadmap/scene-content.md` (C1) and `docs/roadmap/neural-rendering.md` (N1–N4; ADR 0022 proposed MSL tensor-module exception). Planned boundaries, not capabilities: no neural, clustered-geometry or ray-traced path exists; clustered local lighting is implemented.
## Status
Status, order and per-milestone records live on the public board <https://github.com/users/AmanThuL/projects/2> (views: Execution order, Timeline, Status board). Load only the milestone you need:
- `gh issue list -R AmanThuL/Luminex --label epic --state all --limit 200` lists every milestone; `--state open --label epic` lists the open ones.
- `gh issue view <n> -R AmanThuL/Luminex` reads one epic or slice; its body holds the compact record (Outcome, Delivered, Gates, Limits, Acceptance, Links, Record, Evidence). Failed gates stay failed there.
- The Next item: `gh project item-list 2 --owner AmanThuL --limit 300 --format json --jq '.items[] | select(.status=="Next") | "\(.content.number) \(.title)"'`, or the Next column of the board's Status board view. The query needs a token with project scope (`gh auth refresh -s read:project`); without one, use that column.
- ADR 0021 (`docs/decisions/0021-gpu-scene-handoff-contract.md`) owns the approved scene-identity/update handoff contract.
- M5.6 evidence restore: `docs/guides/gpu-submission-archive.md` (tag `m5.6-gpu-submission-evidence`).
- Full historical records: `git show docs-records-final:docs/milestones/<series>/<file>.md`.
## Commands
- Clone with `git clone --recursive` so `RojoRHI/` (a git submodule of the public `rojo-rhi` repository) populates; a plain clone or a new worktree instead needs `git submodule update --init` before configuring.
- Setup (once): `brew install xmake`, `xmake setup`, which fetches pinned ThirdParty deps (metal-cpp,
  slang, Dear ImGui docking-branch commit, imgui-node-editor, pinned MIT ImGuizmo, Geist 1.7.2 (SIL OFL 1.1) and Codicons 0.0.46-24 fonts/licenses), Damaged Helmet, the CC0 Studio
  Small 09 HDRI, and the official ~78 MB Crytek Sponza OBJ+PNG archive into gitignored
  `Assets/Fetched/`, with upstream provenance/license metadata.
  Setup deterministically converts Sponza to uncompressed core glTF, then bakes every material
  image referenced by Sponza, Damaged Helmet and the Milk Truck into a deterministic offline mip chain
  (`Tools/TextureBake`, DDS + manifest) that scene loading prefers over its in-process fallback;
  pins and hashes are in `xmake/setup.lua`. Setup re-applies the maintained ThirdParty patches
  idempotently: a tree already carrying the current patch is left alone, and one carrying an older
  revision is restored to the pin before patching. Metal 4 requires the offline toolchain:
  `xcodebuild -downloadComponent MetalToolchain`; shader libraries have no runtime-source fallback.
- Optional courtyard: `xmake setup --san-miguel` downloads the official ~511 MiB archive, converts
  its realtime OBJ at authored meter scale with diffuse alpha cutouts and `N_` tangent normals,
  and bakes referenced textures. `Assets/Fetched/SanMiguel/` preserves source metadata, license and
  conversion provenance; archive and converted-tree hashes are pinned in `xmake/setup.lua`.
- Editor setup (once, for clangd): `xmake project -k compile_commands` writes
  `compile_commands.json` (gitignored); without it clangd reports spurious diagnostics.
- Configure explicitly: `xmake f -m release -y -P . --rojorhi_backend=metal4` for local GPU work,
  or `--rojorhi_backend=null` for hosted/CPU checks. Build: `xmake -P .`; run: `xmake run -P . App`.
  Current consumer suites: `xmake test -P . Tests/unit Tests/gpu`; Null `Tests/unit` is CPU-only,
  while Metal `Tests/unit` contains device cases. Name groups instead of a plain `xmake test`.
  Luminex links `RojoRHI` and app-shell's `RojoRHIImGui`; standalone commands: `RojoRHI/AGENTS.md`.
  `--rojorhi_dir=../rojo-rhi` builds against a sibling RojoRHI checkout instead of the pinned
  `RojoRHI/` submodule (the default), for co-developing the two; Luminex `main` keeps the pin.
- **Gotcha**: Tests has `set_default(false)`: first `xmake build -P . Tests`, then use CWD `build/macosx/arm64/<mode>/test` for direct execution/shader lookup.
  GPU regression uses `[gpu]~[.]`; hidden diagnostics require explicit filters.
- Theme colors: `python3 Tools/Theme/generate_tokens.py --check` validates generated C++/Figma outputs; `--audit` prints 48 contrast pairs. CI runs freshness; root policy runs `Tools/check_literal_colors.py`. Shape/density/type are shared C++ constants, not generated colors.
- Format: `xmake format` (check: `xmake format --check`) · Policy: `xmake policy` (also runs
  `check_module_deps.py`/`check_source_headers.py`; `check_module_deps.py --link` needs a build, so
  CI runs it after Build). `RojoRHI/` is a git submodule; the root `policy` task runs `Tools/check_submodule_pin.py` (fails unless the pinned commit is reachable from `rojo-rhi`'s `origin/main`) but no longer walks the component's own checkers, which run in `rojo-rhi`'s own CI. Two-repository rule: a Luminex commit never edits a file under `RojoRHI/`; an RHI change is a `rojo-rhi` commit that reaches Luminex as a pin bump.
- **Gotcha**: `xmake policy` run from inside a nested git worktree silently validates the outer checkout instead of the worktree: xmake resolves its project root to the outermost ancestor directory holding an `xmake.lua`. A worktree also needs `git submodule update --init` once after creation, before configuring, or `xmake f` fails at the missing `RojoRHI/` checkout.
  In a worktree, run the checkers directly from its root instead: `python3 Tools/check_project_policy.py`; `python3 Tools/check_module_deps.py`; `python3 Tools/check_source_headers.py`; `python3 Tools/check_cpp_comments.py --public-api-docs error` (first regenerate that worktree's `compile_commands.json` with `xmake project -k compile_commands -P .`, a prerequisite the comment checker reads, not a checker itself); `python3 Tools/check_cpp_layout.py`; `python3 Tools/check_submodule_pin.py`.
  `RojoRHI/`'s own checkers (`check_project_policy.py`, `check_shader_imports.py`, `check_cpp_comments.py`, `check_rhi_headers.py`, `check_cpp_layout.py`), format/policy tasks and Python suite (`python3 -m unittest discover -s RojoRHI/Tools/tests -t RojoRHI`) run from inside the mount with `-P .`, e.g. `python3 RojoRHI/Tools/check_project_policy.py`; they are no longer part of Luminex's root `policy` task, and run in `rojo-rhi`'s own CI.
- Every render family, its tests and FrameDataBench build on RojoRHI v2. The active frame is CPU or GPU visibility (optional previous-frame HZB occlusion and independent reference) and clustered light lists → shadow → scene/sky/IBL with Off, Direct or Clustered local lights → exposure → native or vendor temporal reconstruction → bloom → display → optional light diagnostics → HZB build → UI. Module and layout checks cover every
  project source; a source no target compiles fails.
  All Source headers remain checked standalone, with pure builders/types visible. Screenshots and schema-5 measurement join each frame's retired lighting status. `xmake build FrameDataBench` builds the frame-data benchmark; `Tools/Bench/frame_data_paired.py --baseline <frozen v1 FrameDataBench> --candidate <this build>` compares the two, refusing timing when their `--verify` digests differ (both support `--selftest`).
- Scenes: `xmake run App` opens the editor maximized to the display's usable bounds, with Sponza
  selected by default (File > Open Scene catalog); `--windowed` keeps the fixed 1280×720
  default size instead. Offscreen: `xmake run App --screenshot <out.bmp>` or `--scene
  <sponza|material-lab|temporal-lab|san-miguel|visibility-lab|light-lab|path.scene.gltf> --screenshot <out.bmp>`. `--frames N`
  (default 1) renders N frames before writing the last (the temporal warmup control), advancing
  the scene's animation by 1/60 s and following its camera track (if any) between them.
  `.png` uses tagged PNG with display/frame metadata; `.bmp` preserves the historical bytes.
  In both windowed and screenshot runs, `--temporal <off|raw|taa|metalfx>` (default `taa`; a bare
  `--temporal` also means `taa`) selects the reconstruction, and
  `--temporal-view off|motion|reprojection|reprojected|rejection|weight|age`
  selects a diagnostic overlay (naming a view still implies temporal on; `--temporal off` with a
  non-`off` view is an error). Example: `xmake run App --scene temporal-lab --frames 32 --temporal-view
  rejection --screenshot out.bmp`. `--render-scale <0.5..1.0>` (default 1.0) sets the render scale
  the temporal path reconstructs from (conflicts with `--temporal off` below 1.0, since the temporal
  path is what reconstructs a sub-output render). `metalfx` requests the device temporal scaler,
  with Native TAA fallback when unsupported or creation fails; `rejection`, `weight`, and `age`
  conflict with `--temporal metalfx`. Vendor scale is clamped to the supported range, and Native TAA
  stays the default and reference. Running the binary directly requires CWD = its
  build dir (shaders resolve relative to CWD). Sponza's first load decodes its referenced textures;
  expect several seconds in a debug build.
- Visibility: `--classify cpu|gpu` (CPU default), GPU-only `--classify-check`, `--visibility cull|off`, `--submission direct|indirect|batched` (cull/indirect defaults; GPU forbids direct). Lab-only `--lab-instances N` defaults 4096. `--occlusion on` adds previous-frame HZB under GPU/cull; `--occlusion-check` uses an independent ID oracle;
  `--hzb-level K` visualizes a mip; `--lab-occluders N` (walls) and `--lab-layout ground|lattice` (ground default; lattice reproduces the pre-palette instance set) are lab-only. `--measure out.json --warmup W --frames N` records schema 5 costs; `--unscored` permits instrumentation/check mode. Paired controls and retired diagnostics: `docs/guides/gpu-visibility.md`.
- Local lights: `--local-lights off|direct|clustered` (Clustered default); unshadowed point/spot lights affect opaque/masked surfaces. LightLab `--lab-lights N` defaults 256, `--lab-light-pile P` defaults 0, N≥1 and N+P≤4096; each grid light shows an unsaved emissive lantern scaled by range, and one lantern stands for the pile, following orbits, edits and enabled flags. Sponza authors 16 static lights; its `--local-light-rig on|off` defaults on, with explicit off disabling all rig lights while retaining IDs/rows. Its camera rail tours both corridor levels in 120 seconds through the atrium. `--light-check` and non-off `--light-view off|count|overflow|missed` require Clustered (non-off views conflict with temporal/HZB views); diagnostic measurement requires `--unscored`. `LMX_LIGHT_CHECK_DUMP` writes raw frame-keyed CPU/GPU list evidence for checked screenshot/sequence runs to a new path. Schema 5 joins retired lighting to every frame, including Off/Direct/zero-live; `lightingGpuMs` sums `lmx.pass.light.*` separately from scene cost. `Tools/Bench/lighting_paired.py --control local` compares Direct/Clustered; `--control zero --parent /frozen/parent/App` compares parent schema 3, 4 or 5 (`--parent-schema`) with candidate schema 5; `Tools/Bench/parent_paired.py --parent <App> --binary <App>` compares five scenes' default runs with a parent build under the parity-gate cost rule. `Tools/Lighting/missed_oracle.py` audits PNG pixels/manifests. These tools support `--selftest`. Procedures: `docs/guides/gpu-debugging.md#inspect-local-lighting`. [Default decision](https://github.com/AmanThuL/Luminex/issues/128): family 2 lossless lists and scoped family 3 exact images passed; Direct remains the reference.
- Sequences: `--capture-sequence <directory> --frames N --warmup W` saves N numbered PNGs (or `--capture-format bmp`) after W
  unsaved frames at 60 Hz, plus a v3 camera/settings/status/display/container/UI manifest with loaded document path/hash, into a new or empty directory.
  It conflicts with `--screenshot`; vendor fallback fails the sequence. `Tools/TemporalCompare/`
  builds synchronized Raw/Native/MetalFX reports and optional CPU LDR-FLIP maps of final sRGB output;
  these measure differences against Native TAA, not ground-truth accuracy or realtime performance.
- Debug: Metal validation `MTL_DEBUG_LAYER=1 xmake run App`; GPU capture: press `c` in-app, or use
  Debug > Capture Next GPU Frame in the main menu (shown with its `C` shortcut); both need
  `MTL_CAPTURE_ENABLED=1`. Then open the .gputrace in Xcode. Automated runs: `LMX_MAX_FRAMES=N`
  exits after N attempted frames; `LMX_CAPTURE_AT_FRAME=N` captures without a keypress;
  `LMX_CLOSE_WINDOWS_AT_FRAME=N` closes detached windows; `LMX_RESIZE_WINDOW_AT_FRAME=N` shrinks the main
  window to 800x600 points at frame N and grows it to 1280x720 100 frames later, through the resize path a drag takes. `--open-window performance|graph|gallery|session`
  opens a tool window; Debug `--rhi-validation` enables the tracker (Release refuses it; measurement disables it).
  `LMX_DYNAMIC_RESOLUTION_BUDGET_MS=<ms>` starts the editor with dynamic resolution on and that GPU
  budget before the frame loop begins, and logs every controller scale change at INFO, the
  automation hook for controller-settling evidence. Performance publishes a coherent 60-retired-
  frame rolling snapshot at 4 Hz, with sortable pass costs, frame interval/FPS, extents and memory.
  The docked Performance summary and detached Live tab share that snapshot. Live has expandable stage rows and sortable #/Average/Latest; More > Individual pass rows adds Min/Max/Samples sorting. Freeze holds both surfaces; More > Clear history empties even frozen data; Resume waits for new samples.
  Details opens/focuses Live. Timed-pass sum excludes presentation, driver and untimed GPU work.
  Render Graph owns a detached native window and publishes one owned frame at 4 Hz, including
  exact matched timings (never averages). First data/Resume publish immediately; later topology
  changes wait for publication. Freeze latches the displayed frame through scene switches.
  Physical temporal-resource alternation preserves unchanged canvas identity/navigation while
  details retain exact physical resources. Dump exports the displayed frame, including frozen.
  Stage groups and two-or-more scene-import pins collapse by default; double-click expands/collapses. The header has Freeze/Resume, Fit graph/selection and 1:1; More holds Reset layout, Columns (0 = no wrap) and Dump. Frozen/stale status is visible; memory stays in Details. Dump notices expose Copy path/Reveal. See `docs/guides/gpu-debugging.md`.
- Hosted macOS uses Null: Release `build-test` and Debug `tracker`. The tracker job requires both
  Renderer cases in JSON discovery before `./Tests "[tracker]"`; local commands: `docs/architecture/rojorhi.md#tests`. Docs-only changes run policy alone.
  Renderer/RHI/shader PRs also require `MTL_DEBUG_LAYER=1 xmake test -P . Tests/gpu` on Metal 4 Apple Silicon before merge.
- Editor uses Geist Sans Regular/Medium (body 16), Geist Mono 13/16 and Codicons on a 16-point grid; Sans/Medium digits force 9.6 at 16, Mono keeps native advances. App stages Fonts/licenses/provenance. Missing Medium/Mono falls back to Regular, missing Regular to embedded; each missing face warns once. Missing Codicons uses labeled buttons and one warning. UI zoom: View > UI Scale, 75–150%, persisted; toolbar percentage/Cmd+0 resets to 100%, Cmd+-/Cmd++ adjusts outside editing. Controls: RMB look, WASD move, Q/E down/up; Help > Controls explains movement.
  The toolbar owns Play/Pause, Stop, Step, time and rail follow when available; the window title names the scene. Tight rows hide gizmo tools first, then the activity verb, then time into Play's tooltip, then zoom; the activity mark and actions remain. Scenes load Stopped. First Play captures camera/time and animation-owned object poses/emissive strength and tracked light positions; Step advances 1/60 s and pauses.
  Stop/scene switch restores the captured preview and resets motion/temporal/exposure; rendering settings and unrelated edits are outside restoration. Performance > Measure owns Warmup/Frames, Start/Stop, results and Export. Start requires stopped playback and dynamic resolution off; during a run the transport shows progress with only Stop enabled. Closing Performance leaves the run active; completion/Stop retains results without reopening it.
  Playback, metric freeze and graph freeze are independent. View > Reset Camera (Home) restores authored pose/lens and stops follow; View > Frame Selected (F), also in Hierarchy's context menu, fits reliable object bounds. View > Editor Camera selects the camera in Inspector; View > Selection Outline toggles the editor-only outline. F, Home and C do nothing during text entry, popups or RMB look.
  Hierarchy follows document and imported source nodes, with Environment, collapsible groups, keyboard navigation and search Clear. Enabled flags combine through ancestors; off rows retain identities and differ from culled rows. Generated groups start collapsed and rows say "Generated by <lab>"; generated-object poses are locked, generated lights retain session edits; filters retain selection. Frustum-rejected names stay selectable, with hover/Inspector reasons. File > Open Scene owns catalog loading/retry and source names disambiguate per scene.
  Window > Rendering opens Reconstruction, Resolution, Visibility, Occlusion, Submission, Lighting, Display and Scene tables. Environment Inspector owns saved Exposure/Bloom/Shadows and document resets; Sky/IBL are read-only. Topic headers hold scoped Reset; Reconstruction starts open. Controls precede readings and collapsed Diagnostics; timings link to Performance. Visibility/Occlusion/Submission/Lighting readings publish every 250 ms; warnings stay immediate.
  View > Debug View is the grouped temporal/lighting/HZB selector, with disabled reasons. The viewport legend title also switches views, HZB has a mip stepper, and Close returns to Final. Invalidated views return to Final with a notice. Rendering topics keep no competing view selector.
  Inspector headers show a leading enabled box, subject, kind, a read-only Static label and box, and reset; the local-light header enables/disables full LightId identities without losing edits/orbits. Local-light fields edit position/color/intensity/range and spot direction/cones, with authored/current-orbit reset. Lighting Reset restores mode/check and clears the bounded LightLab pile while preserving individual edits. Measure disables edits and freezes the initial enabled population.
  View > Gizmo and toolbar after Step choose View Q, Move W, Rotate E, Scale R, Transform Y and World/Local X, transient Move/World defaults. Tools hide first under tight width; choice remains available during Measure while handles are inert. Text/popup/RMB/other-surface focus guards apply; camera WASD/QE stays unchanged. Scale is local TRS in pinned ImGuizmo; World/Local affects Move/Rotate, Combined uses SCALEU. Escape restores drag-start pose; selection/tool/scene/playback/measurement/focus/viewport changes end interaction, stale activation generations cannot apply; no Undo. Inspector grids reflow below 260 base UI points, vectors share the label row as X/Y/Z or R/G/B fields when three fit and stack otherwise, object transforms read Position/Rotation/Scale with space/units in tooltips; disabled Static checkbox explains file-authored mobility, enabled remains live; SceneSession guards Static/generated-object/animated/measuring poses across Inspector/reset/bridge/gizmo, and IDs/bounds/frame numbers sit in Diagnostics. Delayed tips explain controls and reset scope; defaults/recovery are in `docs/guides/gpu-debugging.md`.
  Native macOS Luminex/File/Edit/View/Window/Debug/Help menus share `MenuModel`/`runMenuCommand`; Edit serves focused text fields; Window adds Minimize, Zoom, Enter Full Screen and Close, and Cmd+Q quits from any focus. The unbundled `App` process names itself Luminex for the menu title and About panel. Other platforms retain ImGui menus. Schema 6 persists nine visibilities, scale, appearance and density in build-local `imgui.ini`, alongside docking and viewport bounds. Rendering tabs beside Inspector; compact Performance tabs beside Console; Inspector/Console are selected on default construction. Detailed Performance and Render Graph are detached, closed by default, with separate Window toggles.
  Schema 5 restores unchanged with Session hidden. Schema 4 restores without rebuilding with Auto/Comfortable. Schema 3 migration keeps six visibilities, valid scale and detached bounds, shows the two new panels and rebuilds main docks once; later schema 6 launches restore. Schema 2 rebuilds defaults keeping valid scale; unknown schemas use defaults. Missing scale is 100%.
  Window > Reset Default Layout preserves scale, appearance and density, closes detached Performance/Graph and resets Performance's next-open bounds; ordinary launches retain both geometries.
  Debug > Capture Next GPU Frame and C share capability/pending/result state; unavailable startup explains `MTL_CAPTURE_ENABLED=1` and relaunch. Success notices show Copy path/Reveal for six seconds; failures retain reasons until dismissed/replaced. Pending capture waits for a drawable. Scene-only captures omit transport/selection cues.
  Console retains 2,000 entries/2 MiB and truncates messages at 16 KiB, with UTC/severity. Search and minimum-severity chips filter the display. Scroll-up freezes rows while logging continues; bottom/↓ N new resumes, and the chip stays visible at zero. More owns Clear and Copy visible; Clear keeps filters/freeze and counts arrivals from Clear, while Copy exports the held matching view.
  Console prints loss counts only when nonzero; search help holds full statistics. Header counts may lag rows by one frame. Search never executes commands.
- Appearance: View > Appearance selects Auto (system)/Light/Dark; Auto Unknown resolves Dark. View > Density selects Comfortable/Compact; both persist. `--appearance auto|light|dark` is windowed-only, rejects screenshot/sequence/measure, and stays nonpersistent until a View choice clears it. Forced Aqua/DarkAqua/nil applies to main/detached windows and `NSApp.mainMenu`; the OS controls the menu-bar strip. Reduce Motion snaps the 160 ms color fade.
- Window > Style Gallery opens a nonpersistent, titled, closable detached 21-set catalog with Current/Dark/Light previews. Session consumes shared proposal/attention/actor widgets. Window > Session reviews file/bridge proposals, sets Listen and the per-connection ceiling, approves Apply commands/plans and exports held Console evidence. `--session` is windowed-only; `python3 Tools/Session/lmx_session.py query status` inspects, `--wait-tier settings set temporal off` waits for operator ceiling/approval on the same connection, `query log --after-sequence N` pages the bounded log (10,000 actions, replies under 1 MiB). No automatic approval; ReadOnly starts each connection. Unknown or repeated argument members answer `invalid`; at most 8 approvals await or run and 64 bridge proposals pend, beyond which requests answer `busy`. Lowering the ceiling or replacing the scene (Open, catalog, Revert, `scene.open`) cancels awaiting approvals; Approve/Deny ignore clicks for 0.5 s after the card changes. Save refuses an unreviewed on-disk change; bridge cards survive Save/Save As. Headless children start without editor descriptors or `LMX_*` variables; Listen reclaims a stale same-user socket. Client exits 0/2/3 (success, error response or invalid input, transport). See `docs/guides/agent-session.md`.
- Documents: six checked-in `Assets/Scenes/*.scene.gltf` files use LMX_scene schema 2 with saved lab meshes/materials/images, immutable .scene.geometry.bin/texture PNG companions in contentHashes and separate animation buffer; referenced assets stay Assets-relative; placements of one file share its decoded content and GPU resources, and an animated root group of placements carries them on its track. Absent mobility is Static; imported overrides use nearest source ancestor then placement, schema 1 loads Static objects/Movable lights and Save upgrades; mobility is file-only. See proposed docs/decisions/0031-scene-document-content-and-mobility.md; Helmet is in MaterialLab, Truck in TemporalLab; LightLab's market is rebuilt by `Tools/Scenes/integrate_light_lab.py`. `--scene <id|path>` works in every run mode. File > Open…/Save/Save As…/Revert and Cmd+O/Cmd+S/Cmd+Shift+S manage the pair; Save/Save As/Revert require Stopped and no Measure. Dirty `*` appears in the title and the Hierarchy root shows the operator dot; Open/switch/Quit/close confirm Save/Discard/Cancel, Revert Discard/Cancel. Save before Open finishes before the chooser. View > Set Scene Camera from View explicitly saves the editor pose; Stop introduces no dirty changes. Generated edits and CLI masks stay session-only. Save As rejects aliases of all active companions and copies immutable content under the new stem; existing hashes must match, absent files install with ordinary rollback, which is not crash atomic. Loaded hash is JSON then animation only, geometry/images covered by contentHashes. Scene-only captures omit gizmos; native UI traces do not certify scene-encoder isolation; [the UX6 issue](https://github.com/AmanThuL/Luminex/issues/204) retains limits. See `docs/guides/scene-documents.md` and [the UX3 issue](https://github.com/AmanThuL/Luminex/issues/187) for failure and GUI limits.
- Document validation: after `xmake test -P . Tests/unit`, run `python3 Tools/Scenes/validate_documents.py` from the worktree root (pinned Khronos validator, Rosetta required). Canonical JSON/buffer bytes determine dirty; manifest 3/measurement 5 hash the loaded pair, excluding unsaved edits. Workspace uses schema 6; schema 5 restores unchanged with Session hidden; PNG metadata stays unchanged. Icons stage beside App; windowed AppKit startup applies the provisional FACET B2.2 PNG (owner approval pending), headless skips it and a missing PNG warns once.
- GPU debug: `MTL_CAPTURE_ENABLED=1 LMX_CAPTURE_AT_FRAME=N LMX_MAX_FRAMES=N+10
  LMX_CAPTURE_PATH=/tmp/out.gputrace xmake run -P . App`;
  open the trace in Xcode or decode it with `python3 Tools/GpuDebug/gputrace_dump.py`, which reads
  schema-2 sidecars (owner metadata, named Addr roots). Timings: `python3 Tools/GpuDebug/profile.py`.
  `LMX_GRAPH_DUMP=/tmp/out.txt xmake run App` writes the first compiled frame once; paths must be
  absolute. Interactive Dump exports the displayed frame. Procedures, recovery and exposure/bloom
  parity checks: `docs/guides/gpu-debugging.md`.
## Architecture
`Source/Core` (lmx:: `Diagnostics/`, `IO/`, `Math/`, `Containers/`, `Util/`; public spdlog/glm)
and root `RojoRHI/` have no dependency on each other. Luminex uses the dependency-free `RojoRHI/Include/rojoRHI/RHI.h` value API; `Render/Common/RhiLog` forwards its message callback to
spdlog/Console. The component owns Metal translation, arenas, residency and deferred destruction;
`RojoRHIImGui` exposes `rojoRHI/ImGuiAdapter.h` only to app-shell. `Engine/Gpu/GpuContext` owns device,
graphics queue, numbered frame/idle fences and copied retired timings; submit → main/platform
present → endFrame is explicit. Owner handles/views expire before the context; mapped Upload writes
require paced retirement. `TextureRef` creation metadata is immutable, not current state.
`Render/Graph/TextureStateTable` separates logical observer uses from physical mip/layer frontiers;
readback restores exact current state and propagates checked failures. Frame constants use
`uploadFrameData`/`pushRoot`, Addr and module-owned view/sampler indices; loop/SDL resize/teardown: `docs/architecture/rojorhi.md`.
`Source/Engine/Asset` (lmx::asset: CPU DDS/glTF/Radiance HDR/PNG/BMP loaders and writers,
GeometryGenerator, deterministic environment/IBL generation, texture baking,
repository asset discovery, clip data and sampling, `Document/` CPU scene model/look/reader/writer/orientation, shared immutable DocContent meshes/materials/images with contentHashes, DocMobility and saved TRS/KHR_animation_pointer animation and `Model/JsonTokens` over the sole cgltf implementation; depends on Core only) + `Source/Engine` outside `Asset` (lmx::engine: `View/Camera`,
`Geometry/` CPU `MeshData`/`Vertex`, `Lights/LocalLightMath`, `Material/AlphaMode.h`,
`Lights/LocalLight.h`, `Scene/DrawItem.h`, `Lights/DirectionalLight.h`, `Scene/MotionClass.h`,
`Scene/SceneTables.h` shared row ABI, `Scene`, GPU
DDS/cubemap/IBL uploads, environment rig, source names, shared mesh bounds/world-row updates, initial camera,
document preflight/instantiation with source-node bindings and appendDocumentContent saved mesh uploads, playback and previous transforms; generational `InstanceId`/`MeshId`/`MaterialId`/`TextureId`/`LightId` reject stale/foreign handles; add/finalize builds one immutable rebased vertex/index pool including sky. Stable row slots survive removal/reorder; three paced table buffers per kind update only dirty rows. Growth doubles capacity and retires old buffers at lastFrame+3; new instances seed their previous pose;
object `kInstanceDisabled = 4u` retains rows while CPU/GPU/shadow/outline/HZB paths exclude contribution; own flags combine through ancestors; localLights() includes disabled identities, enabledLightCount()/render liveLightCount count enabled lights, and only pre-finalize authored lights receive orbit indices; depends on Core, Asset and the public RojoRHI headers) → `Source/Render` (lmx::render: `Graph/`, `Renderer/`, `Gpu/`, `Common/` and ten shader-matched `Passes/<family>/` folders, every one built; depending on Engine's `Camera`/`SceneTables.h` vocabulary: the
validating `RenderGraph`: raster/compute/copy/external passes with per-subresource uses (including
extra color attachments) over imported resources and over one-frame transients the graph creates,
dead-pass culling from declared sinks only, conservative aliasing of lifetime-disjoint transients
into `TransientPool`'s per-frame-slot placement heaps, and a `CompiledFrameRecord` per frame
(schedule, barriers, transient lifetimes and assignments, memory totals) that `GraphDump.h` renders
as deterministic text; `CompiledFrameRecord.h` owns the observer contract; graph compile/transitions/validation/ranges are separate units; `FrameDeclaration` shares graph execution;
`SceneView.h` describes mesh ranges/textures and borrows CPU rows plus five geometry/material GPU buffers and live-only lights, produced from a scene by `Render/Renderer/SceneViewBuilder.h`'s `buildSceneView`; 240 B instances/48 B meshes carry world/local AABBs. Active CPU five-plane visibility feeds three paced GPU row/argument pairs through separate Upload staging pairs. Flat ScenePass112/Draw16/Sky32 and ShadowPass48/Draw16 roots select rows through Addr; 144 B material rows carry their texture views; 24 B indirect records carry drawId. Indirect and batched modes push one draw root per pass and direct mode one per run; scene pipeline groups of 512 or more records draw with one counted draw; 28 Scene and 3 Shadow pipeline states remain. `--classify gpu` runs `GpuVisibility`'s classify/scan/emit passes into the same paced buffers. Opt-in `HzbStage`/`Occlusion` consume previous source-space depth with global coverage invalidation; `OcclusionReference` checks direct IDs and recovery at retirement. The Renderer retires production and reference in one transaction through frame N-3 before draw growth; a retirement error is sticky and fails `declarePasses`/`drainVisibilityAfterIdle`, which callers treat as terminal. `resize` prepares the pyramid pair with every other replacement before committing any. `Renderer` imports five read-only geometry/material `lmx.scene.*` buffers, live-only `lmx.scene.lights`, plus `lmx.draw.rows`/`lmx.draw.args` and composes `ShadowStage`/`SceneStage` and private `ExposureStage`/`BloomStage`/`DisplayStage`; these own pipelines/resources and declare histogram exposure
(clear/accumulate/resolve with bounded adaptation, GPU-resident `{applied, previous}` feedback into
the next frame), bloom (threshold/downsample/bilinear upsample), display-transform, and, opt-in via
`SceneView::temporal.enabled` (on by default since M6.2), motion/reactive/reconstruction passes
(reproject diagnostic, the `TemporalResolve` stage's native TAA/TAAU, raw history commit, or vendor
packing plus external reconstruction, debug view) into a graph consuming a plain `SceneView`;
`AlphaMode::Mask` uses dedicated scene/auto-exposure/shadow pipelines sharing texture-alpha × factor
alpha cutoff coverage, with optional two-sided shading; color/depth/motion/reactive are discarded
together. Cutoff/flags come from shared material rows; AlphaMask is a pure function and its old per-draw block is retired. Pipeline variants stay separate; glTF BLEND is unsupported (ADR 0018).
`fitShadowOrtho` and friends are free functions;
`Temporal.h`/`TemporalHistory.h` hold the motion convention, jitter sequence, active render extent
and reset-reason derivation (ADR 0013, narrowed by ADR 0016); `TemporalResolve` has native/upscale/vendor/diagnostic declaration units sharing the
reconstruction contract, ping-pong slot ownership, the native/upscale kernel-selection rule and
frozen constants (ADRs 0014–0016); its composed `VendorTemporalScaler` translates invalid motion to
zero motion/reactive one, writes reciprocal applied exposure into one `R16Float` texel, and maps
motion/jitter/content extents. The scaler resets on engine reset, vendor re-entry or recreation;
engine history stays valid across native/vendor switches. `lmx.pass.temporal.vendor.pack` feeds
`lmx.pass.temporal.vendor`, with native fallback/status and extent-scoped creation retry (ADR 0017).
`ResolutionController` is a pure, App-driven policy that proposes a render scale from a retired frame's summed GPU pass time (ADR 0016)) →
`Source/Scenes` (lmx::scenes: six-document `SceneLibrary`, generator registry, source bindings and fallible pure `exportSceneDocument`; canonical JSON/buffer comparison derives dirty state, retaining immutable imported-pose baselines and excluding generated/preview/CLI edits; document cameras/lights/rails and MaterialLab/TemporalLab/LightLab saved objects replace C++ authoring, VisibilityLab objects (palette files, layout and terrace grade in generator params)/LightLab lights retain generators, Helmet/Truck live in the labs; depends on Core, Asset, Engine and public RojoRHI; linked by AppModel, App and Tests) →
`Source/App/Model` (AppModel static library linked by App and Tests; `Options/`, `Scene/`, `Graph/`, `Performance/`, `Console/`, `Capture/`, `Workspace/`, `Session/` and `Rendering/{Settings,Temporal,Lighting,Visibility}/`; generated color palettes/63 ImGui + 19 node mappings, pure appearance/type/density, schema 6, menu/provenance/activity/Gallery models;
pure editor/capture models, shared SceneSession pose locks, GizmoModel/GizmoDrag with activation generation, document tree/workflow/mailbox and record observers; Tests compiles its own C++ only, with `Tests/<path>/` mirroring `Source/<path>/` (a case sits beside the Source subject it asserts), with shared headers only in `Tests/Support/` and golden files only in `Tests/Golden/`; no SDL/ImGui/Metal/
RenderGraph dependency. `SceneSession` retains per-scene authored transform/light defaults on
first activation and performs targeted current-time edits/resets; editor/capture call `prepareFrame` after `beginFrame` before declaration. `SceneTableDisplay` formats the Scene tables topic counts/capacities, writes, slot, growth and retirement. `EditorRenderDefaults` defines
independent rendering reset scopes; `SelectionBounds` uses Core's shared AABB transform (`Math/Aabb.h`) on mesh bounds
for framing. `TemporalEditorState` owns scene generation, camera cuts, persistent reset events
paired with declared-frame counts, and compatible live retired timing. Renderer's
per-frame reset field retains its original meaning. `DynamicResolutionState::lastObservedFrame`
is the consumed/skipped publication cursor; `lastMeasurementFrame` pairs with the last controller
measurement. `MeasurementRun` shares exact frame/GPU joins with serialized-retirement headless and unscored interactive runs. `FrameRecordRing` retains declaration-time counts/extents/context with compiled
records; `GraphSnapshot` owns live/frozen 4 Hz copies and arrival freshness; `DebugView`, `MenuBarFit`, `EditorIcon`, `NoticeQueue` and `PassStages` own editor choices. `ConsoleLog`/`ConsoleModel` own bounded
thread-safe logging and filtered/frozen display) →
`Source/App` (`Shell/` owns main and EditorShell partials; `Headless/` owns Screenshot/Measurement/OcclusionValidation; `Panels/` groups Scene/Inspector/Rendering/Viewport/Graph/Performance/Console/Gallery/Session/Shared;
`EditorSession` pumps proposals/approved commands after native menus and before `EditorDocuments`/drawable acquisition; listener/mailbox models own one same-user socket thread, `ChildRun` owns headless jobs. `EditorDocuments` adopts successful save/reread/hash together. See `docs/architecture/app-session.md`; protocol/trust ADR 0030 is Proposed. `EditorWorkspace` owns settings callbacks, default docking and UI-scale controls; `EditorInput` owns camera input. Inspector subject units share private `InspectorInternal.h`; dispatch/row helpers stay in `InspectorPanel`.
SDL3 editor: Hierarchy/Viewport/Inspector dock with Rendering beside Inspector and Performance summary beside Console below; detailed Performance and Render Graph own detached native windows. `EditorStyle.h` shares responsive fields/tips; Rendering separates requested/effective/available reconstruction; Performance metric details retain CPU classify/prepare, compatible retired GPU and last-observed controller timings. Temporal
off shows Off/N/A and full resolution while retaining requests. `DiagnosticLegend` supplies
shader-derived viewport legend chips and Raw placeholder notes; native menus own commands and the toolbar owns playback/gizmo/activity/zoom; theme application precedes NewFrame and per-window appearance follows platform-window updates. App-only ImGuizmo dependency is wrapped solely by Panels/Viewport/ViewportGizmo.cpp for clipped UI drawing; App alone declares
`Render/Passes/SelectionOutline/SelectionOutline` silhouette/scene-depth/composite passes into a separate SDR target; graph costs remain
visible, while ordinary Renderer/offscreen paths and temporal histories are untouched.
`EditorActions`/`ActionFeedback` share capability-aware results while the frame loop executes
capture. `DynamicResolution.h` drives the shell-owned controller from retired timed-pass sums.
`GraphNodeModel`/`GraphLayout` preserve logical canvas identity across physical temporal instances.
Editor/capture loops share session playback/views/motion and declaration/retention, but own their
waits, UI sink and presentation scheduling; full structure: `docs/architecture/overview.md`).
`LightClusters` mirrors fixed 16×9×24 pixel-aligned froxels; `LightClusterStage` owns three paced reset/count/scan/fill slots with 128 lights/froxel and 65,536 indices. Shared `LocalLights.slang` selects Off/Direct/Clustered, loading light rows, froxel records, index lists and frame params through the scene root's addresses; PassUniforms stays 400 B. Normal-footprint filtering broadens only punctual specular alpha; authored roughness/directional/IBL remain unchanged. Zero-enabled frames add no light import/pass. `LightingStatus` joins declaration-time mirror and retired GPU lists/counters; post-display Count/Overflow/Missed diagnostics preserve scene/history. `LightingDisplay` owns 250 ms coherent readings with immediate warnings; accepted ADR 0023 owns the contract; validation records retain failed historical gates.
`Render/Renderer/DisplayDomain.h` names the opaque 8-bit SDR BT.709/sRGB/PBR Neutral output; Renderer exposes it to capture metadata and
the read-only Rendering > Display diagnostics (domain, encoded SDR UI, backing scale and 1:1 status).
Asset `PngImage` owns tagged PNG read/write; RHI is SDR-only. Build: unit-local `xmake.lua`, shared `xmake/` tasks/rules/setup. `xmake/luminex_shaders.lua` selects entries for `rojorhi.slang` and backend library extensions; LuminexLayout/TestLayout probes check Source/oracle roots separately. Shaders: `Shaders/Common/` owns
Encode, Lighting, LocalLights, Shadow, Motion, Tonemap, SceneTables and AlphaMask. Each pass family's entries and local modules live in `Shaders/Passes/<family>/`:
ScenePass/ScenePassAuto, ScenePassMask/ScenePassAutoMask, ShadowPass/ShadowPassMask, Sky/SkyAuto,
HistogramAccumulate, ExposureSeed, ExposureResolve, BloomThreshold/BloomDownsample/BloomUpsample,
DisplayTransform, TemporalReproject, TemporalResolve, TemporalUpscale, SpatialUpscale, TemporalDebugView, VendorTemporalPack (with module TemporalCommon),
SelectionMask and SelectionOutline (editor-only).
`Shaders/Tests/` owns FrameDataQuad and the sampler/shadow/fullscreen/MRT/compute-image/buffer-hazard/full-field scene-table ABI oracles. `RojoRHI/Shaders/Tests/` is the RHI component's own tree of conformance shaders over its public `RojoRHI` module. LightClusterCount/Scan/Fill feed the scene passes' address-based local-light loop and LightDebugView draws its diagnostics, and `Shaders/Tests/PunctualLightOracle` holds the shipped punctual light against its CPU mirror. Runtime basenames stay unchanged; frame walkthrough: `docs/architecture/frame-pipeline.md`.
## Hard rules
- C++23. No Metal 3 fallback (`MTLGPUFamilyMetal4` required). 3 frames in flight.
- Expected failures return checked `lmx::Result<T>`; local misuse uses `LMX_ASSERT`, RHI valid usage is checked in Debug. GPU objects always get labels.
- xrepo deps only as needed (current: libsdl3, glm, spdlog, catch2, cgltf, stb). ThirdParty/ and
  Assets/Fetched/ are fetched via `xmake setup`, pinned in xmake/setup.lua, never committed.
- Integration uses squash merge, normally one commit per milestone; keep staged work in one final PR
  where practical. Preserve validation revisions before branch deletion; see `docs/conventions/commits.md`.
- Engineering and documentation follow `docs/conventions/`. Every commit compiles, passes the
  relevant tests and `xmake policy` (including private-header visibility and shader import checks).
- Experimental source does not live on `main`. Preserve accepted evidence with an immutable tag
  and develop a new experiment on a short-lived `exp/<topic>` branch; only conclusions, ADRs, and
  adopted production code return to `main`.
- Lighting math runs in scene-linear space and is pre-exposed before the scene target sees it;
  authored scene color constants, including the scene clear color, decode via `lmx::srgbToLinear` in `Core/Math/Color.h` once at scene build or
  pass declaration. Encoded UI tokens stay in the SDR UI domain. Nothing upstream of `Shaders/Passes/Display/DisplayTransform.slang` encodes sRGB.
- Public-facing copy (README, GitHub About, release text, gallery captions) leads with shipped
  rendering behavior and uses plain feature themes for future work. It never exposes milestone
  numbers, task/plan status, or an unimplemented backend as a current capability. `CLAUDE.md`
  imports this file, so the same rule applies to Codex and Claude Code.
- Workflows run on GitHub-hosted runners only, since a fork's pull request runs them: policy fails
  on `self-hosted`, in any case, on any line of a file under `.github/workflows/`.
## Update policy
Refresh this file whenever a command, architecture contract, or hard rule changes.
