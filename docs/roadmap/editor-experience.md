# Editor Experience

**Status**: Accepted

Part IV of the [rendering roadmap](../roadmap.md) owns editor usability and the presentation of
rendering evidence: UX1 before M7.1, then UX2 to UX4 between R4 and N1, then UX5 and UX6 before
N1. The [2026-09-14 audit](../research/2026-09-14-editor-uiux-audit.md) found that the shipped
controls expose substantial capability, but clipped data, ambiguous states and an unstable graph
make that capability difficult to inspect. This part owns the accepted boundaries; state and
evidence live on the [board](https://github.com/users/AmanThuL/projects/2).

## Placement and ownership

UX1 sits after interface gate B and before M7.1, so the technical handoff review is neither
invalidated nor repeated; it changes project priority only. UX2 to UX6 sit after R4 and, in the
cross-track order, before N1, so new editor and scene code lands in the restructured tree, scenes
are saved documents before the learned-rendering lab starts, and N1's surfaces are designed once in
the new design system. Rendering Foundations owns the image, temporal and display contracts;
GPU-Driven Hybrid Rendering owns scene identities and tables, visibility and lighting; Codebase
Refactoring owns structural reorganization. The editor improves through those contracts, and later
renderer features consume its presentation conventions as they add real data.

## Direction by milestone

- **UX1 · usability and diagnostics.** A person can find a scene subject, understand and restore its
  settings, read the active rendering configuration, identify expensive work and inspect a stable
  frame without guessing clipped text, inferring color meanings or reading the terminal. Priorities
  P1 to P3 cover Performance, Inspector, status correctness (requested, effective and available
  modes stay distinct; disabled dependencies explain why), a stable Render Graph, scene
  identification, diagnostic legends, playback and recovery, capture and dump feedback, and visual
  consistency. P2 and P3 are part of completion, not polish. One overall interaction and visual
  design precedes individual panels, and each stage leaves a usable application.
- **UX2 · editor surfaces.** Every control has one home where its task belongs: the viewport shows
  the image and overlays that describe it, a transport controls time, panels show controls before
  readings, and status appears when it is abnormal. No capability is lost except redundant routes;
  scene-only screenshots stay byte-identical.
- **UX3 · scene documents and hierarchy.** A scene is a saved valid glTF 2.0 document under
  `Assets/Scenes/` (punctual lights, cameras and animations, and one `LMX_scene` extension for
  asset references, overrides, lab generators, enabled state and the saved look). An operator opens
  it, disables an object, edits a light or the look, saves, relaunches and finds the same scene.
  The Hierarchy shows scene content only, and an authored disabled state is never confused with
  culling. Renderer configuration stays with the session and CLI
  ([ADR 0028](../decisions/0028-scene-document-contract.md)). Gates here compare the converted scenes
  with the parent as measured and use one owned re-baseline instead of the refactoring protocol.
- **UX4 · design system and themes.** One token-driven design system replaces ImGui's default
  style. An operator picks Auto, Light or Dark once and the whole editor, including detached native
  windows, follows; both themes meet WCAG 2.2 AA contrast; the design language says who acted on a
  value (the operator, the editor's automation or a session) and what is session-only or running,
  with the same marks on every surface; drawing stays within a measured budget of flat ImGui. The
  macOS menu bar is native chrome built from one platform-neutral menu model, with ImGui menus kept
  elsewhere ([ADR 0029](../decisions/0029-design-system-token-contract.md)).
- **UX5 · agent session.** Automated work keeps arriving through documents, the CLI and pull
  requests; UX5 makes it visible and reviewable in the editor without an in-process runtime. A
  change to a scene reaches the operator as a proposal with an actor, a summary and evidence links,
  reviewed before it applies; a local command bridge issues the CLI's commands with attribution,
  permission tiers and plan-level approval; every action is logged and exportable with its
  evidence ([ADR 0030](../decisions/0030-session-protocol-and-trust.md)).
- **UX6 · scene authoring.** Lab objects are saved in the scene document; each object and light
  says whether it may move; an operator moves a movable subject with a viewport gizmo and cannot
  move a static one. Mobility is authored in the file only and honored by the Inspector, gizmo and
  bridge ([ADR 0031](../decisions/0031-scene-document-content-and-mobility.md),
  [ADR 0032](../decisions/0032-vendored-imguizmo.md)).

## Completion gate

Standing acceptance tasks for the editor, run on the actual application. Later editor milestones
cite this section and add their own gates. Unverified gestures are recorded as unverified, never as
a pass inferred from source or screenshots.

- Start with `xmake && xmake run App`, retaining the native macOS title bar. Verify restored and
  Reset Default Layout states at the maximized usable display bounds and at a 1280 × 720 pt client
  window. Core labels, values and actions remain readable and reachable; narrow content reflows or
  scrolls deliberately rather than clipping essential data.
- In Sponza and, when installed, San Miguel, search for a subject, distinguish duplicate names,
  locate the selection in the viewport, edit its transform and restore it. Filtering leaves no
  unexplained Inspector content, and missing optional content has an actionable state.
- Switch Raw, Native TAA and MetalFX, toggle temporal inputs and dynamic resolution, and read
  requested and effective reconstruction, render and output extents and timing freshness correctly.
  Disabled diagnostic views and capability fallback are explained; no unavailable value appears as
  a valid zero.
- Find the most expensive measured pass, explain latest versus rolling average and the timed pass
  sum, freeze metrics, clear history and resume without mixing snapshots or stale states.
- Under default Native TAA, retain graph selection, group state and pan and zoom for at least ten
  seconds across history-slot alternation. Freeze a frame, inspect its resources and matched
  timings, dump that same record, then resume live. Genuine topology changes remain visible.
- Read every supported debug view using its legend and return to Final; identify a selected
  object's axes; operate TemporalLab playback, step and reset; recover changed camera, light and
  rendering settings.
- Complete dump and capture workflows with visible output paths or actionable failure reasons, in
  capture-disabled startup, capture-enabled success and recoverable failures.
- Exercise menus, panel visibility, workspace persistence and reset, detached graph close and
  reopen, keyboard focus, fly-camera gestures and docking gestures.

Retain before and after screenshots and action records outside published source and apply the
[engineering evidence rules](../conventions/engineering.md#validation-evidence) by change risk. UI
work neither closes historical exceptions nor substitutes for GPU and image validation.

## Boundaries and deferrals

Retain ImGui, the native maximized main window, the independent undocked Render Graph window,
versioned workspace persistence and the AppModel and module layering. Preserve Native TAA as the
default and the SDR, UI and capture domains. Fix observer data where truthful presentation requires
it; do not alter rendering algorithms to improve a status label.

- **Deferred from the editor track.** Viewport picking beyond what UX6 specifies, a general Undo and
  Redo stack, an asset browser or database, layout-preset management, theme editing, side-by-side
  image comparison and a general event-log product. A bounded read-only Console and contextual hover
  help are included.
- **Deferred by milestone.** UX3 defers create, duplicate, delete and reparent, importing into an
  open scene and persisting renderer configuration. UX4 defers high-contrast variants, user theme
  editing, blur and glow effects, Windows chrome until a validated host exists, and a new icon set.
  UX5 defers an in-process runtime, autonomous apply without approval, multi-user sessions, live
  viewport readback and MCP or network transports. UX6 defers snapping, material editing, changing
  mobility inside the editor and any renderer use of mobility.
- GPU scene identities and tables stay with M7.1; the editor may show source names and scene-local
  identifiers for disambiguation without presenting them as durable GPU IDs. No renderer feature,
  new backend, HDR path or UI framework replacement expands this track.

## Candidate: offline pipeline editing

An unscheduled candidate with no step or gate until it is discussed. The idea is to edit the
rendering pipeline without a running renderer, then launch Luminex and see the same graph live.
Today `Renderer::declarePasses` composes stages in code every frame and the Render Graph window is a
read-only view of each frame's compiled record.

- **Stage-level pipeline document (the starting point).** A checked-in file lists catalog stages
  (shadow, scene, light clusters, HZB, exposure, bloom, temporal, display) with enabled state,
  parameters and connections, and the Renderer interprets it. Each stage publishes a static, GPU-free
  description of its ports and parameters so a tool can load, validate and lay out a pipeline
  without a device. Graph compilation runs on the CPU, so an offline dry run can show schedule,
  barriers and lifetimes; memory totals need a size model. Hard parts: cross-frame edges (exposure
  feedback, temporal ping-pong, previous HZB) become explicit previous-frame ports, CLI modes become
  preset documents, and the document hash joins capture manifests and measurement reports.
- **Pass-level wiring** (Falcor-style graph editing) breaks the private invariants of multi-pass
  stages and is several times the size. Not recommended.
- **Shader node authoring** is out of scope.
- **Open questions.** Whether the purpose is toggling and rewiring existing stages or adding new
  passes; placement relative to N1, whose learned passes need insertion points; and whether offline
  means the App without a scene or a separate tool.

[Candidate issue](https://github.com/AmanThuL/Luminex/issues/242).

## Milestones

- UX1 · Editor usability and diagnostics → https://github.com/AmanThuL/Luminex/issues/165
- UX2 · Editor surfaces → https://github.com/AmanThuL/Luminex/issues/182
- UX3 · Scene documents and hierarchy → https://github.com/AmanThuL/Luminex/issues/187
- UX4 · Design system and themes → https://github.com/AmanThuL/Luminex/issues/193
- UX5 · Agent session → https://github.com/AmanThuL/Luminex/issues/200
- UX6 · Scene authoring → https://github.com/AmanThuL/Luminex/issues/204
- Candidate · Offline pipeline editing → https://github.com/AmanThuL/Luminex/issues/242
