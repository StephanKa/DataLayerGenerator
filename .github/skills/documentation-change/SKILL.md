---
name: documentation-change
description: 'Use when the user asks to draft or update documentation with evidence-based review; for review-only requests use doc-review, and route requirements, ADRs, and API comments to their owners.'
---

# Documentation Change

Follow [the shared AI policy](../../instructions/core-policy.instructions.md).

## Use And Boundaries

- Use for an explicitly requested documentation change or review within the target repository's documentation policy.
- Documentation Writer drafts or edits only authorized documentation. A review-only request does not authorize edits; `doc-review` reports findings without applying them.
- Requirements, ADRs, and API comments remain with their relevant specialists and established ownership. Do not invent facts, commands, or approvals.

## Procedure

1. Establish audience, requested outcome, document paths, source of truth, scope, and approved actions. Inspect project guidance and the relevant implementation or other evidence. Ask if the canonical source or scope is unclear.
2. For an authorized change, have Documentation Writer draft or edit from verified behavior and existing conventions. Identify unknowns instead of guessing. Stop for authorization before broader edits or material changes to behavior, contracts, or documentation structure.
3. Request a read-only `doc-review` of the bounded scope against the sources. If available, use `prose-checker` for Markdown wording; it is optional and its metrics are advisory. Route requirements, ADR, and API-comment work to the appropriate specialist. Return selected findings to their owner only within approved scope.
4. Have Verify check relevant links and documented commands when authorized and appropriate, using the target repository's checks. Report side effects, failed or unavailable checks, and any commands not executed. Repeat relevant review and checks after revisions.

## Output

Report scope and changed documents or review-only status, evidence sources, actual handoffs, review findings, exact checks and results, unknowns, and remaining approvals or risks.
