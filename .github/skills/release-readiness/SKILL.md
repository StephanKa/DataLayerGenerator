---
name: release-readiness
description: 'Use when the user explicitly asks to assess a named candidate against the target release policy; do not use to perform or publish a release.'
---

# Release Readiness

Follow [the shared AI policy](../../instructions/core-policy.instructions.md).

## Use And Boundaries

- Use for an explicitly requested release readiness checklist or review, not for performing a release.
- Read-only by default: do not edit release notes, commit, create or move tags, push, publish artifacts, or otherwise alter release state. Command execution and its side effects require authorization.
- Follow the target repository's release policy; do not assume a particular hosting service, tag format, or packaging mechanism.

## Procedure

1. Obtain the candidate revision or existing tag, intended version, review scope, release policy, `build.md`, and authorized checks. Inspect worktree state and applicable project guidance; ask when the candidate or policy is unclear.
2. Review applicable versioning and changelog entries, migrations, compatibility claims, package contents, release metadata, and mandatory gates against the target's documented policy. Identify missing or inconsistent evidence, not assumed requirements.
3. Have Verify execute authorized documented checks and report exact commands, results, and side effects. If a check needs an existing candidate tag or artifact, verify its availability first; do not create one to enable the check. Report unavailable or unapproved gates rather than substituting a pass.
4. Have Reviewer review the candidate and evidence read-only where requested or required. Route domain-specific findings to the relevant specialist. Return fixes to their owners only with appropriate authorization; this workflow does not apply them.
5. Summarize readiness against each applicable gate. Stop for unresolved failures, missing evidence, policy decisions, or any requested release-state change.

## Output

Report candidate and policy references, checklist findings and evidence, actual role participation, exact checks and results, unavailable/tag-dependent gates and reasons, blockers, and a qualified readiness assessment. Never imply publication or approval occurred.
