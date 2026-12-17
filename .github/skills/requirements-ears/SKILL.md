---
name: requirements-ears
description: 'Write, review, or deterministically migrate traceable stakeholder, system, and subsystem requirements using EARS.'
---

# EARS Requirements Workflow

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) and [the documentation guidance](../../instructions/documentation.instructions.md). Use the repository's existing requirements format and conventions. `templates/docs/requirements.md` is an optional starter from the bootstrap's `templates` category; it may not be installed in a consumer repository.

## Use And Boundaries

- Use when the user asks to write, refine, trace, or review stakeholder, system, or subsystem requirements in EARS form.
- Formalize scope supplied by the user or Product Owner. Do not choose product scope, optionality, architecture, subsystem boundaries, or approval status.
- If source facts or decisions needed for a requirement are missing, ask or record a traceable TBD; do not infer them from implementation convenience.

## Workflow

1. Establish the repository's requirements location, identifier scheme, status vocabulary, and traceability conventions.
2. Confirm scope and authoritative inputs with the user or Product Owner; resolve missing decisions through questions or explicit TBDs.
3. Write or review the hierarchy and EARS statements using the patterns, optional-feature rules, and quality checks below.
4. When migrating a legacy requirements document that has unlinked IDs and only the parent/child traceability table, use `python .github/skills/requirements-ears/tools/migrate.py <requirements-file> --tests <mapping.json> --dry-run` to review the deterministic conversion. The JSON mapping must contain every system requirement ID, with each value a list of test-link destinations relative to the requirements document; use an empty list only when verification is not test-based. Local targets must exist. After reviewing the diff and obtaining authorization, rerun with `--apply`; the tool migrates in place, preserves the original as `<requirements-file>.pre-traceability.bak`, and refuses to overwrite an existing backup. The tool rejects unsupported or ambiguous input instead of guessing.
5. When available, run `python .github/skills/requirements-ears/tools/trace.py <requirements-file> --json` to check IDs, required fields, hierarchy, optional-feature conditions, and linked traceability tables. Treat findings as structural checks only; the tool does not evaluate link destination existence, requirement quality, or approval. Return the changed IDs, open decisions, and checks performed.

## EARS Patterns

- **Ubiquitous:** `The <system> shall <response>.`
- **Event-driven:** `When <trigger>, the <system> shall <response>.`
- **State-driven:** `While <state>, the <system> shall <response>.`
- **Unwanted behaviour:** `If <trigger>, then the <system> shall <response>.`
- **Optional feature:** `Where <feature> is included, the <system> shall <response>.`
- **Complex:** Combine conditions only when the behavior genuinely depends on each condition, for example `While <state>, when <trigger>, the <system> shall <response>.`

Use one pattern per statement where practical. Do not force a requirement into EARS if its trigger, state, or response is unclear; ask the user to clarify it.

## Requirement Hierarchy

Write requirements at these linked levels:

1. **Stakeholder (STK):** high-level needs, outcomes, and constraints expressed from the stakeholder perspective. Keep them solution-neutral.
2. **System (SYS):** observable system behavior organized under identified features. Record whether each feature is mandatory or optional.
3. **Subsystem (SUB):** behavior allocated to a named subsystem or component and traceable to its system-level parent.

Treat features and options as attributes that organize system requirements, not as an extra requirement level. Do not invent subsystem names or allocations; use architecture documents or ask the user or Architect when they are not established.

Traceability from system to subsystem requirements is one-to-many: one system requirement may map to multiple subsystem requirements, while each subsystem requirement has one system requirement parent. In the traceability table, list those subsystem IDs together in the system requirement's `Child IDs` cell. Explain why any system requirement has no subsystem children.

## IDs and Traceability

- Use stable IDs such as `STK-001`, `SYS-001`, and `SUB-<SUBSYS>-001`, following any existing repository scheme instead when present.
- Assign feature IDs such as `FEAT-<NAME>` and identify each feature as mandatory or optional.
- Give each requirement one ID, one parent (except top-level stakeholder requirements), an applicable feature/option, and a verification method.
- Never reuse or renumber an existing ID. Mark withdrawn requirements `Deprecated` and retain their traceability history.
- When the optional commit traceability policy is adopted, preserve IDs and status fields used by its registry lookup. Return affected IDs for commit trailers under the [Git policy](../../instructions/git-workflow.instructions.md); do not mark a requirement approved just to pass that gate. Commit references supplement, not replace, the hierarchy and verification matrices.
- Check that every system requirement traces to a stakeholder need or has a stated rationale, and that every subsystem requirement traces to a system requirement. Identify parents with no children and explain why.
- In the requirements document, add a stable explicit HTML anchor matching each requirement ID in lowercase immediately before its heading (for example, `<a id="sys-001"></a>` before `### SYS-001 - ...`). Use Markdown links to those anchors for parent and child IDs in requirement fields and trace tables.
- Include a system-to-subsystem overview table with exactly the columns `System Requirement` and `Subsystem Requirements`. List every system requirement once and link all of its allocated subsystem requirements in the same row; explain any system requirement with no subsystem allocation.
- Keep a traceability table with `Parent ID`, `Child IDs`, and `Coverage or allocation note` columns. Link every requirement ID in it to its in-document anchor.
- Also include a system verification matrix with exactly these columns: `System Requirement`, `Subsystem Requirements`, and `Related Tests`. Include every system requirement once, link its ID and each allocated subsystem requirement to their in-document anchors, and list every related test as a Markdown link directly to the test file or specific test case. If no test applies, state that explicitly and name the verification method; do not invent a test.
- Keep test links repository-relative when possible. Link to the test source or test documentation itself, optionally including a line or test-case anchor (for example, `[test_name](../tests/test_file.cpp#test_case)`); a plain test name is not a trace link.

## Optional Features

- Confirm with the user whether a feature or option is optional; do not infer optionality from phrasing or implementation convenience.
- State the selection boundary for each option. Apply the EARS optional-feature pattern to system requirements that exist only when the feature is included.
- Preserve the same `Where <feature> is included` condition in every subsystem child whose behavior only applies to that option. If the subsystem exists only for the option, record that allocation explicitly too.
- Keep mandatory baseline behavior separate from optional behavior. Do not make an optional feature a prerequisite for a mandatory requirement unless the user confirms that relationship.

## Quality Review

For each requirement, check that it:

- describes one externally observable behavior or constraint;
- uses `shall` for obligations and has a clear actor and response;
- defines triggers, states, boundaries, units, and tolerances precisely enough to verify;
- avoids vague terms, unexplained acronyms, implementation design at stakeholder/system level, and multiple unrelated obligations;
- has a suitable verification method: test, analysis, inspection, or demonstration;
- has consistent parent, feature/option, allocation, and child traceability;
- does not conflict with another requirement or silently weaken a parent requirement.

## Clarification and Status

- Ask the user about missing actors, triggers, values, units, error behavior, acceptance boundaries, feature optionality, or subsystem allocation. Batch related questions and offer clearly labeled candidate values only as proposals.
- Do not turn assumptions into requirements. Record unresolved details as `TBD-<n>` with the question and affected requirement IDs; requirements containing a TBD remain `Proposed`.
- Use `Proposed`, `Approved`, and `Deprecated` only when compatible with the repository's status scheme. Never mark a requirement `Approved` without explicit user confirmation.
- Separate verified repository facts from user-provided decisions and unresolved questions.

## Return

Summarize the requirement files and IDs affected, hierarchy/feature traceability, verified facts versus assumptions, open questions/TBDs, approval status, and checks performed. Do not claim requirements are approved unless the user explicitly approved them.
