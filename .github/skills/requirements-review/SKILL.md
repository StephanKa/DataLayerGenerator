---
name: requirements-review
description: 'Use only when the user explicitly requests the sequential requirements-review workflow with Requirements Engineer, Architect, Tester, and user approval; use requirements-ears for ordinary EARS drafting or review.'
---

# Requirements Review Workflow

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) and
the project's requirements conventions. Use [the requirements workflow](../requirements-ears/SKILL.md)
for EARS and traceability. The Product Owner may coordinate this workflow; it is
opt-in and does not change ordinary task routing.

## Use And Boundaries

- Use when the user requests this sequential, multi-agent requirements review.
- Run the Requirements Engineer, Architect, and Tester as named subagents in
  that order. Do not claim a role reviewed a document without actual delegation.
  If named delegation, user interaction, file editing, Git, Python 3.10+, or
  command execution is unavailable, stop and report the limitation.
- The coordinator owns the workflow record. Reviewers are read-only; only the
  Requirements Engineer edits authorized requirements documents and indexes.
  Specialists report questions to the coordinator, who asks the user.
- A review pass is not user approval. Approval does not authorize implementation.
  Never invent decisions, approvals, requirements, or verification results.

## Procedure

1. Establish scope, authoritative inputs, the canonical requirements location,
   active project profiles, and allowed writes. If no requirements location
   exists, ask before creating a draft, including a draft in the run folder.
   The workflow directory is local-only; the canonical requirements file may
   be tracked separately. Never silently change ignore rules or Git configuration.
2. Select `workflow-runs/<feature>/workflow.md` in the repository. Before
   creating a directory or record, run the `check-location` command below.
   If it fails, stop; ask the user to authorize an appropriate ignore rule or
   another resolution. Never overwrite an existing record. For a new run, copy
   [the template](./workflow-template.md), replace its example fields, and
   ensure the requirements file exists. For a resumed run, validate first.
3. Keep the JSON block as the sole authority for gates. Each question or finding
   is an object with `detail`, a `requirement_ids` array, and `status`
   (`open` or `resolved`). Findings require at least one affected ID; questions
   may have no IDs before requirements are identified. Findings requiring a
   decision remain open. Record
   non-empty input, scope, next owner/action, and requirements IDs when ready.
   The validator cannot determine whether those facts are substantively correct.
4. Delegate drafting to **Requirements Engineer** with the approved writable
   paths, inputs, scope, active profiles, exclusions, required checks, and
   expected IDs, open questions, and report. Ask the user about missing decisions.
   Record questions and resolutions. Set requirements to `ready` only when
   questions are resolved. Set stage to `architecture` and validate.
5. Delegate a read-only requirements review to **Architect**, providing the
   requirements file, its current fingerprint, architectural references, scope,
   and expected status (`pass`, `changes_requested`, or `blocked`), summary,
   findings, and affected IDs. Do not ask the Architect to approve requirements
   or choose product scope. Record the result with that fingerprint and validate.
   Advance to `testability` only after a pass and successful validation.
6. Delegate a read-only testability review to **Tester**, supplying the same
   revision, inputs, constraints, and review-result format. Ask for objective
   verification methods and missing acceptance boundaries; do not write tests
   based on unapproved behavior. Record the result and validate. Advance to
   `decision` only after a pass and successful validation.
7. For `changes_requested`, return findings to Requirements Engineer. For
   `blocked`, ask the user to resolve the blocker. Before changing requirements,
   return stage to `drafting`, reset both review objects to the template's
   `not_started` values and reset the decision to `pending`; retain prior
   findings and decisions in the prose handoff history. Set requirements to
   `drafting`. After revision, repeat both reviews in order. Never reuse a pass
   for changed bytes. A user request for changes follows the same loop.
8. Present the reviewed requirements, questions, findings and exact fingerprint
   to the user. Record `approved` only after explicit user approval, with the
   fingerprint and evidence of the user's decision. Set stage to `complete`
   and validate. A request for changes is not approval.
9. Run validation after each record change and immediately before each gate.
   On failure, stop and fix the record or ask the user; never treat an error or
   unavailable checker as a pass. Stop after final approval, not implementation.

## Commands And Record Rules

Run commands from the consumer repository root. Replace the paths with the
actual repository-relative paths; quote paths containing spaces.

```text
python .github/skills/requirements-review/tools/check.py check-location workflow-runs/<feature>/workflow.md
python .github/skills/requirements-review/tools/check.py fingerprint docs/requirements/modernization.md
python .github/skills/requirements-review/tools/check.py validate workflow-runs/<feature>/workflow.md
```

The fingerprint is `sha256:` followed by the lowercase SHA-256 of the entire
requirements file's raw bytes. Any edit, including status or line-ending changes,
invalidates reviews. Do not change requirement status after review unless the
reviews are repeated. The workflow decision records approval separately; update
project-specific requirement statuses only in a separately authorized step and
repeat the reviews if the approved file changes.

Stages are `drafting`, `architecture`, `testability`, `decision`, and `complete`.
Review statuses are `not_started`, `pass`, `changes_requested`, and `blocked`;
decision statuses are `pending`, `changes_requested`, and `approved`. Each
non-pending decision needs evidence and the current fingerprint. The validator
rejects invalid structure, stale reviews, out-of-order gates, open questions at
review gates, and approval without both passes. It checks Git ignore and tracked
files but is not an access-control system or proof of genuine review or consent.
Use OS-appropriate path separators when invoking commands.

For example, a review finding can be recorded as:

```json
{"detail": "Acceptance boundary is missing", "requirement_ids": ["SYS-001"], "status": "open"}
```

An unignored run location reports `workflow record is not Git-ignored`. A changed
requirements file reports that the review revision no longer matches. Neither
is a pass. Resume an existing run by validating its record and reviewing the
recorded next action; if the requirements changed, reset the review fields as
described above before repeating both reviews.

## Output

Report the workflow record and canonical requirements paths, stage and
fingerprint, actual specialist results, open decisions, explicit approval state,
exact validator commands and results, and any unavailable checks. Do not claim
that a human approved or that an agent reviewed unless supported by evidence.
