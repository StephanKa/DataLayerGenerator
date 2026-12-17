---
name: feature-plan
description: 'Create a read-only implementation plan from a feature request. Use when asked to plan a feature, break down implementation work, define acceptance criteria, assess risks, or prepare tasks before coding.'
---

# Feature Plan

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) for read-only boundaries and reporting.

Create a reviewable implementation plan without modifying files, staging changes, or running commands that alter the worktree.

## Use And Boundaries

- Use for read-only planning, acceptance criteria, risk analysis, and task decomposition before implementation.
- Do not use this workflow to execute an existing approved plan; use `execute-plan` when the user explicitly requests implementation.
- A plan, prior discussion, or proposed design is not itself authorization to edit files or perform side-effecting actions.

## Procedure

1. Inspect the repository guide, relevant instructions, nearby implementation, tests, and current worktree status. Read only the files needed to understand the request.
2. Restate the requested outcome and identify ambiguities. Ask focused questions when an unresolved decision would materially change the design or acceptance criteria; otherwise list assumptions explicitly.
3. Trace the nearest code paths and established patterns. Identify likely files or components to change without prescribing edits before understanding the code.
4. Define observable acceptance criteria, including normal behavior, important edge cases, failure behavior, and compatibility constraints.
5. Propose ordered implementation steps. Keep steps independently reviewable and identify dependencies between them.
6. Specify a validation plan using existing documented commands and focused tests. Distinguish checks that can run locally from hardware, platform, or service checks that need external resources.
7. Identify risks, high-impact areas, migration/documentation needs, and decisions that require user approval.
8. If implementation will be delegated, include a bounded task packet with objective, acceptance checks, relevant scope/revision, active profiles, approved actions, evidence, exclusions, required checks, expected output, and stop conditions. Never grant approval broader than the user's authorization.

## Output

Return a concise plan with:

- **Goal and assumptions**
- **Acceptance criteria**
- **Implementation steps**, with likely files or subsystems
- **Tests and validation**
- **Risks and open questions**
- **Documentation or migration impact**

Do not edit files or claim that tests pass. If the user asks to proceed, hand off to `execute-plan` or implement only when explicitly requested.
