# Codebase Refactoring — Module Boundaries (R1)

**Status**: Accepted

Part III of the [rendering roadmap](../roadmap.md): R-series milestones restructure the codebase
between rendering milestones without changing rendered output, RHI semantics or shipped behavior.
R1 follows M6.5 and runs before the
[interface gate B](rendering-foundations.md#interface-gate-b) review that admitted M7.1, so that
review read the restructured tree; R1 prepared the review and approved nothing gate B owns. This
file holds the module-contract rationale, the comparison protocol every refactoring slice uses, and
R1. R2 to R4 are in [Repository, Subsystem and Shader Restructuring](codebase-restructuring.md)
and R5 is in [RojoRHI Interface Port](codebase-rojorhi-port.md). Shared delivery rules stay in the
roadmap entry.

## Why R1

Before R1 the build was a five-target chain, `Core → RHI → Render → Engine → App`. Engine held CPU
decoding and GPU scenes together, the texture-bake tool linked Metal only to reach the decoders,
the renderer and graph sources were near 2,000 lines each with the frame input contract inside
`Renderer.h`, a dozen App sources were compiled by both App and Tests, the test tree was flat with
two files over 3,000 lines, and helpers settled at first use with divergent contracts because
nothing checked direction. [ADR 0020](../decisions/0020-module-layering-and-units.md) records the
inventory and the layering decision.

## Module contract

R1 replaced the chain with a checked layering: each unit has one sentence of ownership and an
explicit dependency set, and anything not listed is forbidden and rejected by the policy checker.
The current units, dependency sets and third-party map live in the
[module convention](../conventions/modules.md); later refactoring milestones amend that page, not
this one. The placement rules the convention states and the checker approximates:

- A helper with no domain meaning and consumers in two or more units, sharing one contract, goes to
  Core. One consumer keeps it local; a domain meaning keeps it in the owning unit
  ([ADR 0026](../decisions/0026-core-charter-and-placement.md)).
- Extraction preserves each caller's contract. Two helpers with different contracts keep different
  names and a test that pins the difference. A behavior change is its own commit with its own
  test, never part of a move.
- CPU decode and validation finish in Asset; GPU creation happens in Engine or Render on the
  render-owning thread.
- Vocabulary shared by a producer and a consumer lives in the lower of the two units in its own
  leaf header, never inside the orchestrator that consumes it.
- Tests link libraries, never loose sources. Every project header compiles standalone.
- Headers stay beside their unit's sources; there is no repository-wide include directory. Moving
  a header does not make it public: build exposure and the dependency rules decide visibility, and
  the checker enforces them. A unit takes a module-local `Include/` and `Source/` split, as the
  RHI has, only when independent consumption or distribution warrants it.

## Comparison protocol

Every R-slice is a pure refactor, proved by comparing each commit with its parent, both built in
one session on one device, with both builds' binary and shader hashes and every output kept in the
slice's evidence bundle outside the source tree. A refactoring slice states any deviation up front.

- Byte-stable artifacts are byte-identical from one run each: graph dumps, capture manifests and
  PNG metadata, baked DDS and PNG, capture schema JSON and bake manifests.
- Tests compare by case, not by file or inventory: every pre-existing case remains present under
  its name or a recorded rename, and passes; new cases are additive; the conformance filter selects
  the same cases. Runs are validation-clean.
- GPU captures compare semantically through the capture dump: pass, encoder and resource labels,
  pass order and uniform layouts are equal, timings excluded.
- Rendered images use the strict parity matrix on both builds for alternating rounds. The plan fixes
  one maximum number of rounds before measurement, extensions included. A case is unchanged when
  every hash the refactored build produced also occurred from the parent build in that session. A
  hash seen only from the refactored build is unresolved, not attributed: the commit merges only
  once a cause is found and fixed or the parent produces that hash within the maximum. At the
  maximum, sampling stops and the slice records the blocker. The reference file, the strict
  runner's failure behavior and any earlier exception stay as they are: no retry until passing, no
  widened exception, no re-baseline. An earlier slice's exception relaxes nothing for a later one.
- Pass labels, schedule and transient assignments do not change. No shader, uniform layout or
  `SceneView` field changes. An RHI public header changes only by moving existing declarations
  into a new leaf header the existing header includes, with no signature, semantic or umbrella
  change.
- One move per commit, renames separate from edits; a namespace rename is one mechanical commit
  reproducible from a recorded substitution; formatting and policy are green at every commit.
  Performance is not a claim of a refactoring slice.

## R1 scope

R1 made the module contract written, enforced and true for the units M7 touches: Asset and Scene
replaced Engine, the frame input contract became a leaf header, App's pure logic became a library,
and the renderer's draw stages became separable. R1.1 to R1.4 were the gate B prerequisite; R1.5
consolidated shared helpers, decomposed over-budget units, made header visibility a checked
property and gave each unit its own build description, and was independent of gate B.

Sequence: R1.1 → R1.2 → R1.3 → R1.4 → R1.5.

**Deferred from R1:** any new rendering feature, shader change or RHI capability; GPU-scene identity
and tables (M7.1 owns them); a second backend; a repository-wide include directory; a shared
cross-domain error type; a logging facade or precompiled headers without a compile-time
measurement; an entity system or general scene database; changing the build system, test framework
or frames in flight.

## Milestones

- R1 · Module boundaries and shared foundations → https://github.com/AmanThuL/Luminex/issues/158

R2 to R4 are listed in [Repository, Subsystem and Shader Restructuring](codebase-restructuring.md#milestones)
and R5 in [RojoRHI Interface Port](codebase-rojorhi-port.md#milestones).
