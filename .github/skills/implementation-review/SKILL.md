---
name: implementation-review
description: 'Use only when the user explicitly requests the gated, multi-agent implementation-review workflow for an approved feature; ordinary implementation follows the project task route.'
---

# Implementation Review Workflow

Follow [the shared AI policy](../../instructions/core-policy.instructions.md).
This workflow is opt-in; it does not replace ordinary task routing or grant
permission to implement merely because requirements have been approved.

## Use And Boundaries

- Use when the user requests this multi-agent implementation and review workflow.
  The Product Owner may coordinate. Delegate implementation to **Coder**, then
  applicable specialist reviews, **Tester**, and finally **Architect**. Do not
  claim a role reviewed a revision without actual named delegation.
- Require explicit implementation authorization, approved requirements and an
  identifiable approved initial architecture. Requirements-review approval alone
  is not implementation authorization. If a design or approval is missing,
  stop and ask; do not invent one. If named delegation, user interaction, Git,
  Python 3.10+, editing, or command execution is unavailable, stop and report.
- The coordinator owns the local record; Coder owns production changes, Tester
  owns test artifacts, and reviewers are read-only. A task packet must specify
  approved paths, actions, scope, revision, inputs, active profiles, exclusions,
  checks, output and stop conditions. Delegation does not expand authorization.

## Procedure

1. Establish the approved feature scope, requirements and initial architecture
   files, evidence of their approval, implementation authorization, test
   ownership, active profiles, baseline Git state and allowed writes. Preserve
   pre-existing work. Resolve missing decisions with the user. Do not change
   public contracts, dependencies, build policy or other high-impact behavior
   without the necessary approval.
2. Select an unused ignored `workflow-runs/<feature>-implementation/workflow.md`
   and run `check-location` before creating anything. If it fails, stop and ask
   for an authorized resolution; do not change Git configuration or ignore rules
   silently. Copy [the template](./workflow-template.md) for a new run, or
   validate the existing record before resuming. Record paths and raw-byte
   fingerprints of the approved requirements and architecture documents, and
   evidence of approvals and implementation authorization. Keep the populated
   record current throughout the run. The files must remain unchanged except
   during the requirements feedback procedure below; other changes require
   necessary approval and a restart of the implementation and review gates.
3. Delegate implementation to **Coder**, with the approved scope and test
   ownership. Coordinate separately authorized test changes with **Tester**.
   Run the narrowest relevant documented checks and record exact commands and
   results. Resolve failures before the review gates; unavailable required checks
   are blockers, not passes. Once the snapshot is computed, associate each check
   with that fingerprint only after verifying that its files and index have not
   changed since the check ran.
4. Inspect the complete scoped change against the recorded baseline, including
   staged, unstaged, untracked, renamed and deleted files. List all implementation,
   test, configuration and documentation paths under review in `implementation.paths`;
   include both old and new names for renames. Do not absorb unrelated user work.
   Compute its fingerprint with the command below and record it, then set the
   stage to `specialists` and validate. The fingerprint includes HEAD, index
   entries, path names, file modes, bytes and missing-file markers, not the diff
   itself. Symlinks are unsupported; stop and agree another review approach.
5. For each of **Security Review**, **Modernization Expert**, **Performance
   Expert**, **Static Analysis Triage**, and **Concurrency Expert**, record
   whether it applies and why. Delegate each applicable review against the same
   exact snapshot, supplying relevant role-specific evidence and constraints.
   A skipped review needs a specific rationale, not a generic default. Static
   analysis triage applies when there are relevant findings; provide the actual
   reports and configurations. Performance review requires a relevant workload
   and measurements when a performance claim is made; unavailable evidence is
   not a measured pass. Record each result, evidence and findings. Reviewers
   cannot edit. All five must pass or be explicitly skipped before Tester.
6. Delegate a read-only implementation testability review to **Tester**.
   Supply requirements, architecture, snapshot, changes, tests and check
   evidence. Ask whether interfaces and logic can be exercised, acceptance
   boundaries are observable, failures can be isolated, and existing tests
   adequately cover the approved behavior. Record the result; advance only on
   a pass. Testability review is not a substitute for running tests.
7. Delegate a read-only final implementation review to **Architect** against
   the approved initial architecture and the same snapshot. Ask about layer and
   dependency boundaries, interfaces, ownership and material deviations. Record
   the result; complete only on a pass. Architect cannot silently approve a new
   design or change the original approval.
8. For `changes_requested`, return production findings to Coder and test-only
   findings to Tester. For `blocked`, resolve the blocker with the user as
   needed. Before any revision, retain prior evidence in the prose handoff,
   reset every review to `not_started`, clear checks and the implementation fingerprint,
   and return to `implementing`. After changes and checks, snapshot again and
   repeat all applicable specialist reviews, Tester and Architect in order.
   Never reuse a pass or skip decision for changed bytes or a changed path set.
9. At any stage, if implementation or a reviewer exposes ambiguous, missing,
   infeasible or contradictory requirements, stop implementation and initiate
   **Requirements feedback** below rather than guessing or silently changing
   behavior. Do not lose earlier findings when resetting the gates.
10. Validate after each record change, before each gate and immediately before
   reporting completion. If a record becomes stale, do not treat it as a pass:
   return to `implementing`, reset reviews and repeat the sequence. Do not
   stage, commit, modify ignore rules, or use external services without approval.

## Requirements Feedback

1. Retain the implementation snapshot, findings, commands and prior decisions
   in the record's prose handoff history. Append a `requirements_feedback`
   object in the JSON record using the shape below; group related findings in
   one round. Record the source, affected IDs (an empty array if unknown),
   original approved requirements fingerprint and a new, distinct, ignored
   requirements-review record path. Check its location before creating it.
   Set its status to `open`, clear checks and the implementation fingerprint,
   reset every implementation review to `not_started`, set stage to
   `requirements_feedback`, and validate the changes together before editing
   requirements. Preserve all earlier feedback objects.
2. Obtain user authorization for requirements edits and decisions. Delegate
   them to **Requirements Engineer** and run the complete
   [requirements-review workflow](../requirements-review/SKILL.md) with the
   feedback, IDs, canonical requirements file and architectural references.
   Populate and maintain its separate record: drafting, Architect review,
   Tester review, and explicit user approval of the reviewed fingerprint.
   That skill stops after approval; it does not authorize implementation.
   If a feedback issue is rejected or no edit is needed, record the decision
   and still complete the reviews and approval for the resulting requirements.
3. If the revised requirements affect the architecture, obtain the necessary
   architecture decision and user approval before resuming; update the approved
   architecture input and fingerprint as soon as the approved file changes.
   Obtain explicit authorization for any
   changed implementation scope. Preserve the existing worktree and do not
   treat revised requirements approval as implementation authorization.
4. After the linked requirements record validates as complete and approved,
   update the implementation record atomically: set the round to `resolved`,
   record its resolution and approved revised fingerprint, replace the
   requirements input revision and approval evidence (copy the linked
   decision's `evidence` exactly), update any newly approved
   scope, architecture and implementation authorization, and set stage to
   `implementing`. Validate before resuming. Run checks and repeat all
   implementation review gates on a fresh snapshot. If blocked or consent is
   unavailable, leave the round open and report the next action.

Example feedback object (replace all values):

```json
{"detail":"Acceptance boundary needs clarification","requirement_ids":["SYS-001"],"source":"Tester review; see handoff","original_revision":"sha256:<original fingerprint>","review_record":"workflow-runs/example-feedback-1/workflow.md","status":"open","revised_revision":"","resolution":""}
```

The checker permits a changing requirements file only while a feedback round
is open. It validates the latest resolved round's linked requirements record
against the current file and approval before allowing implementation to resume.
Earlier records are historical: a later revision may make their file-based
validation stale, so retain their fingerprints and decisions in the handoff.
Do not overwrite a prior requirements-review record for a new feedback round.

## Commands And Record Rules

Run from the consumer repository root, using OS-appropriate path separators:

```text
python .github/skills/implementation-review/tools/check.py check-location workflow-runs/<feature>-implementation/workflow.md
python .github/skills/implementation-review/tools/check.py fingerprint src/example.cpp tests/example_test.cpp
python .github/skills/implementation-review/tools/check.py validate workflow-runs/<feature>-implementation/workflow.md
```

Use the requirements-review checker's `fingerprint` command for each approved
input file. Paths are repository-relative, explicit files, never globs. A missing
path is recorded as deleted; list only actual changed paths. HEAD must exist.
The JSON block is
the sole gate authority. Stages are `implementing`, `requirements_feedback`, `specialists`, `testability`,
`architecture`, and `complete`. Reviews are `not_started`, `pass`,
`changes_requested`, `blocked`, or, for specialists only, `skipped`. A result
requires evidence and the current snapshot; skips require a rationale. Findings
have `detail` and `status` (`open` or `resolved`); a pass cannot have open
findings. Each check records `command`, `result`, and snapshot `revision`; all
checks recorded for a review gate must have `passed` results for that snapshot.

The checker verifies record structure, file fingerprints, review ordering and
local Git-ignore status. It cannot prove scope completeness, approval, role
execution, findings, test results, or the correctness of a skip. The coordinator
must verify those facts and review the actual diff; the checker is not access
control. Fingerprints are not a substitute for an immutable Git revision.

## Output

Report the record, approved input paths and evidence, reviewed snapshot and
scope, actual specialist results and skip rationales, Tester and Architect
results, requirements feedback rounds and linked review records, findings,
exact checks and results, limitations, and next action.
Distinguish a validated record from verified implementation or user approval.
