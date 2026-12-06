# Documentation Conventions

**Status**: Accepted

Documentation has one owner for each kind of fact. A newer lower-precedence document does not
silently override an accepted higher-precedence decision.

## Types and precedence

1. **ADR** (`docs/decisions/`): one durable architectural decision. Accepted ADRs are immutable;
   change them with a superseding ADR. An accepted ADR may receive link-target repairs and the
   personal and machine-string scrub, never decision changes.
2. **Convention** (`docs/conventions/`): enforceable project-wide behavior. Update it with the code
   or tooling that makes the rule true.
3. **Architecture or guide** (`docs/architecture/`, `docs/guides/`, `docs/architecture/frame-pipeline.md`): current
   system shape and operator workflow. These describe the repository as it exists now.
4. **Roadmap** (`docs/roadmap.md` and its parts under `docs/roadmap/`): direction, ordering
   principles, cross-track prerequisites and explicit deferrals. Together they are the sole owner
   of current milestone identifiers, order and milestone-level boundaries, not an implementation
   transcript. The entry
   owns direction, shared delivery rules and the cross-part execution sequence; Rendering Foundations owns M4–M6.5 and interface gate B;
   GPU-Driven Hybrid Rendering owns M7, M8, M10, M11 and independent research; Cluster Geometry
   owns G1–G3, which replaced the retired M9; Codebase Refactoring owns
   the R-series structural milestones, R1 in its first file, R2–R4 in its after-M7 file and R5 in its RojoRHI-port file;
   Editor Experience owns UX1 and its placement before M7.1, and UX2–UX6 and their placement before N1;
   Scene Content owns C1 and its placement before N1;
   Neural and Learned Rendering owns N1–N4, the post-M7 delivery order and the learned-technique
   and hardware policies.
   Define each boundary once and link to its owner from summaries and dependency tables.
5. **Board item** (the public project board, `https://github.com/users/AmanThuL/projects/2`):
   milestone tracking. Epic, slice, task, postmortem and candidate issues carry status, order,
   gate outcome and acceptance. A closed item holds a compact record with the sections Outcome,
   Delivered, Gates, Limits, Acceptance, Links, Record and Evidence. Failed gates stay failed, and
   the decision wording (owner-accepted, owner authorized integration, merged on green CI, closed
   DEFER, retired) is the record's own and is never upgraded. A postmortem is a closed
   `postmortem` issue under the epic it belongs to: symptom, evidence, root cause, correction,
   prevention. The roadmap owns direction, tracks, order and dependencies; each slice's
   outcome, deliverables, exit gate and deferrals are owned by its issue, and changing an accepted
   gate is the owner's decision, recorded in that issue. The board owns state. The original long-form records are readable from the tag `docs-records-final`.
6. **Design and executor plan**: a brainstormed design is the epic issue's body; one too long for
   it becomes a linked sub-issue labeled `design`. An executor plan is the slice's task sub-issues, with
   the plan overview in the epic body. Neither becomes a permanent dependency of source comments.
   The founding design at `docs/decisions/0000-founding-design.md` predates the ADR series and is
   not itself an ADR. At closure, extract durable decisions to ADRs, current behavior to
   architecture and guides, and the outcome to the issue's compact record.
7. **Research** (`docs/research/`): dated evidence and synthesis. It is frozen and non-normative;
   milestone sequences inside it are historical proposals, and decisions derived from it must be
   restated in an ADR or roadmap.

README and `AGENTS.md` are navigation and operation surfaces. They summarize; they do not introduce
new architecture decisions. Current documents cannot depend on closed executor plans.

Public-facing surfaces such as README, GitHub About, release text, and gallery captions describe
what the renderer does now before naming a short set of future feature themes. They do not expose
internal milestone numbers, plan/task status, or present an unimplemented backend as a current
capability. Detailed sequencing and gates belong in the roadmap and on the board.

## Status lifecycle

Use one explicit `**Status**:` field near the top of every ADR, convention, architecture page,
guide, roadmap file and research note.

- `Proposed`: open for decision; not binding.
- `Accepted`: binding and current.
- `In progress`: accepted and still being completed.
- `Implemented`: shipped current behavior; update when behavior changes.
- `Frozen — non-normative`: retained evidence or historical context; never a current rule.
- `Superseded by <link>`: replaced; retained only for provenance.
- `Closed`: resolved; retained for reference.

Milestone state (backlog, next, in progress, in review, done, closed) lives on the board, not in a
`**Status**:` field.

## Writing and links

- Use US English spelling in English prose, UI text, and source comments. Preserve exact external
  names, quoted text, identifiers, paths, and data.

- State the fact first, then rationale and evidence. Use present tense for current behavior and
  dated past tense for a record of finished work.
- Link to symbols, documents, specifications, or stable upstream sources. Do not cite source line
  numbers, commit hashes, review rounds, or task identifiers as explanations.
- Use repository-relative paths in files and examples. Never store a personal home-directory path.
- Keep operational documents concise: README and `AGENTS.md` at most 250 lines; conventions,
  architecture, guides and each roadmap file at most 300 lines. The roadmap uses a short entry and
  named parts instead of a larger single-file exception. These are line budgets, not word limits.
  Frozen research is exempt.
- Keep raw captures, temporary measurements, and recovery bundles outside the published source tree.
