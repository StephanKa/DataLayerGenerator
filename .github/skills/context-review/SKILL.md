---
name: context-review
description: 'Review AI agent context files for consistency, duplication, staleness, placement, and size. Use when asked to review, audit, clean up, or deduplicate Agents.md, instructions, agents, skills, prompts, or profiles, or invoke /context-review.'
---

# Context Review

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) for read-only boundaries and reporting. Apply the rules in [the agent context guidance](../../instructions/agent-context.instructions.md); do not restate them in findings.

## Use And Boundaries

- Use to review assistant instructions, agents, skills, prompts, profiles, and their canonical references for conflicts, staleness, loading scope, and enforceability.
- Do not use for ordinary application-code review or general prose editing; use the relevant code or documentation review workflow.
- This skill is read-only. Report findings and proposed actions; modify files only under a separate explicit request.

Review the requested AI context scope without modifying files. For an explicit repository-wide audit, inspect the complete context set. For a focused question or a single file, limit the map and findings to that scope and name relevant dependencies you did not inspect. Report proposed fixes; apply them only when the user explicitly asks.

## Scope

Include, when present: `Agents.md` and scoped `Agents.md` files, `.github/copilot-instructions.md`, `.github/instructions/`, `.github/agents/`, `.ai/agents/`, `.github/skills/`, `.github/prompts/`, adopted profile files, and documents those files link to as canonical sources.

## Procedure

1. **Choose the check for the target.** For a bootstrap checkout, use `scripts/validate_bootstrap.py`; for a consumer repository, use `scripts/audit_consumer.py <consumer-root> --json` when present. Run only the check relevant to the requested target and authorization. Summarize skipped or unavailable checks; do not repeat checks already covered by a tool.
2. **Build a mechanical inventory.** When available, run `python .github/skills/context-review/tools/inventory.py <root> --json`. Use its file scopes, sizes, and exact-duplicate warnings as evidence; `info` findings mark repeated passages that only link to canonical guidance and are not duplication by themselves. Approximate token counts and duplicate matches are prompts for review, not quality scores.
3. **Map the requested scope.** For a full audit, list each file with its scope (`applyTo`, directory, or on-demand), purpose, and approximate length. For a focused review, map only the target and its directly relevant canonical references.
4. **Check for these issues:**
   - **Conflicts**: two files give incompatible rules for the same situation.
   - **Duplication**: the same guidance is copied instead of linked to one canonical source.
   - **Staleness**: commands, paths, versions, tools, or component names that do not match the repository. Verify claims against build files, scripts, and source layout.
   - **Tool-enforceable rules**: rules already enforced, or reliably enforceable, by formatters, compiler warnings, static analysis, or CI.
   - **Misplacement**: area-specific or profile-specific rules in the root guide, or broadly applicable rules hidden in a narrow scope.
   - **Size**: root guide over the target length, or files that load often but carry rarely needed detail.
   - **Discovery metadata**: `description` or `applyTo` values too vague, too broad, or too narrow to load the file when it is relevant.
   - **Role overlap**: agents or skills with overlapping triggers or responsibilities and no clear boundary.
   - **Unverified content**: placeholders, examples, or proposals presented as project facts.
   - **Untrusted input**: instructions copied from external content without review.
5. **Classify each finding** as `error` (conflict, or wrong fact that misleads agents), `warning` (duplication, staleness risk, misplacement, size), or `suggestion` (wording, metadata, or consolidation).

## Output

Return:

- **Mechanical check results**: commands run and a summary, or a statement that none were available.
- **Context map**: a short table of the files reviewed and their scope.
- **Findings**: grouped by severity, each with file and line, the problem, the evidence, and a proposed action (`remove`, `move to <file>`, `merge with <file>`, `link to <file>`, `enforce with <tool>`, or `rewrite`).
- **Open questions**: facts that could not be verified from the repository.

Do not edit files or claim that a fact is verified without citing the evidence.
