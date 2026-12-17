---
name: bug-fix-regression
description: 'Use only when the user explicitly requests the coordinated bug-fix/regression workflow: diagnosis, authorized fix and tests, verification, and read-only review.'
---

# Bug Fix / Regression

Follow [the shared AI policy](../../instructions/core-policy.instructions.md).

## Use And Boundaries

- Use when explicitly requested to coordinate a bug fix or regression; scale the handoffs and checks to the issue.
- Diagnosis and a proposed fix are not authorization to change production code or tests. Preserve unrelated work and keep the fix within approved scope.
- Reviewer and specialists review without editing; Verify runs checks without repairing failures. Do not claim a role participated unless it actually did.

## Procedure

1. Establish the reported behavior, expected behavior, reproduction inputs, affected revision, acceptance checks, approved actions and writable paths. Inspect the target repository's guidance, `build.md`, test ownership policy, and worktree. Ask when scope or expected behavior is unclear.
2. Have Debug Expert reproduce and diagnose first, identifying evidence, hypotheses, root cause or remaining uncertainty. If reproduction needs unapproved side effects, unavailable resources, or broader scope, stop and ask or report the blocker.
3. Obtain explicit authorization for the fix and tests if not already provided. Coder owns the production fix; Tester owns regression tests, sequenced according to the target repository's workflow. Assign bounded handoffs, including relevant evidence, checks, exclusions, and stop conditions. Route material design, dependency, build, or scope changes for user approval.
4. Verify runs only authorized, documented reproduction/regression and mandatory checks, stopping for approval before any check with unapproved side effects and reporting exact commands and results. Route security, concurrency, API/ABI, performance, or other specialist findings to the appropriate specialist when applicable. Reviewer reviews the resulting scope read-only; return findings to the owning role rather than having the reviewer edit. Repeat affected checks and review after changes.
5. Stop on unresolved blockers, missing approval, or unavailable required checks; do not silently weaken tests or claim a fix is verified.

## Output

Report the issue and scope, reproduction and diagnosis evidence, fix and test changes, actual role handoffs, exact check results or unavailable checks, review findings, unresolved risks, and any approvals still needed.
