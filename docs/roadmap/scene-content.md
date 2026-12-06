# Scene Content

**Status**: Accepted

Part of the [rendering roadmap](../roadmap.md). This track owns the content of the catalog's lab
scenes: what each one shows, what it must keep measuring, and how generated assets enter the
repository's setup. It adds no rendering scope. State and evidence live on the
[board](https://github.com/users/AmanThuL/projects/2).

## Placement and ownership

C1 sits after R5 and before N1. N1 needs none of these scenes, so the placement is a priority
and not a prerequisite. Editor Experience owns the scene-document format and the editor that edits
it. GPU-Driven Hybrid Rendering owns the generators' visibility and lighting semantics. This track
owns the sets built on them and the asset contract. Sponza and San Miguel stay as the references
other renderers also show.

## Shared rules

- Generated content is never committed. Packs are release archives in a separate public
  repository, fetched at setup, pinned by URL and SHA-256, with a license and a provenance record
  for each asset.
- Assets use only what the loader accepts: core glTF 2.0 with metal-rough materials, opaque or
  alpha-masked coverage and rigid node animation.
- A set keeps every probe its lab has, as saved document nodes with unchanged values. Set dressing
  arrives as asset placements. Scene IDs, generators and their command-line parameters stay.
- Triangle, vertex, material and texture-memory ceilings are data that a pack checker enforces
  before a pack is pinned.
- A scene does not imply a capability the renderer lacks. Limits that show in a set, such as
  unshadowed local lights, are stated in its record.
- Asset production runs outside this repository and may run ahead of integration. Scene documents,
  setup pins, generator code and reference hashes change only in an integration slice.

## Direction by milestone

- **C1 · scene sets.** The four labs become authored sets in one shared setting: MaterialLab an
  instrument maker's studio, TemporalLab an orrery court, LightLab a lantern market at night and
  VisibilityLab a field of statue ranks. Five slices in order: the asset contract, pack checker
  and one pilot prop; then one set per slice, MaterialLab, TemporalLab, LightLab (with an emissive
  lantern mesh for each generated light) and VisibilityLab (with a generator that reads a mesh
  palette and lays instances out on the ground, the lattice still selectable). The last slice
  re-captures the lab reference hashes once and freezes the old documents and hashes at a tag.
  Deferred from C1: a glasshouse for transparency to M8.4, a pass road for cascades and atmosphere
  to M8.1 and M8.5, a light room for the transport oracle to M10, and a combined document of all
  sets until cascades, cluster geometry and residency exist. Layers that later features need on
  the four sets, such as glassware, wet surfaces and the statues' dense sculpts for G1.1, are
  delivered with their consumer slices. Block-compressed textures are also deferred.

## Milestones

- C1 · Scene sets → https://github.com/AmanThuL/Luminex/issues/252
