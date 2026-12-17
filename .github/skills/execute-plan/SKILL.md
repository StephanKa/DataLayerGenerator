---
name: execute-plan
description: 'Implement an explicit, user-approved feature plan incrementally. Use when asked to carry out an existing implementation plan, approved task breakdown, or agreed feature steps.'
---

# Execute Approved Plan

Implement only the plan the user explicitly asked to execute. A plan being present in the conversation is not by itself approval to modify files.

## Use And Boundaries

- Use when the user explicitly asks to implement an identified, approved plan.
- Do not infer approval from a plan merely being present, from an earlier planning request, or from delegated work.
- Stop before any materially broader action or unresolved approval decision; report the change needed and ask for approval.

## Before Editing

1. Locate the approved plan and confirm the user asked to implement it. If approval or scope is unclear, ask before editing.
2. Inspect the current worktree, relevant instructions, implementation, tests, and documented build commands. Preserve staged, unstaged, and untracked user changes.
3. Compare the plan with the current code. Report material drift, missing assumptions, or newly discovered high-impact decisions before proceeding; do not silently expand scope.
4. Break the plan into small steps with a focused check for each behavior-changing step.
5. Record the approved actions and scope that the plan actually authorizes. A plan step, delegated task, or available tool does not authorize additional side effects.

## Implementation Loop

1. Make the smallest change for the next approved step, following existing repository patterns.
2. Add or update a correctness test for each behavior-changing code modification, using the repository's test ownership and framework conventions.
3. Run the narrowest relevant test or check immediately. If it fails, diagnose and fix that step before moving on.
4. Re-check the worktree before commands that may write generated files. Do not clean, reset, overwrite, stage, commit, or switch branches unless separately requested.
5. If implementation requires an unapproved dependency, API/ABI change, data migration, hardware access, security-sensitive configuration, or material plan change, pause and ask for approval.
6. Update documentation, changelog, migration notes, or performance records when required by project guidance and the approved plan.
7. When delegating, provide the bounded task packet described in [agent-context guidance](../../instructions/agent-context.instructions.md). Preserve its action limits and carry evidence and unresolved questions back; do not assume delegated context or authority.

## Completion Report

Summarize:

- Plan steps completed, deferred, or changed (with reasons).
- Files changed and important implementation decisions.
- Tests and validation commands actually run, with results.
- Remaining risks, assumptions, or checks unavailable in the current environment.
- Staging or commit state; do not commit unless requested.
