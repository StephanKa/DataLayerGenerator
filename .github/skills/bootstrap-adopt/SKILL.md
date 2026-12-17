---
name: bootstrap-adopt
description: 'Use when the user explicitly asks to plan or apply an initial adoption of this C++ AI-assistant bootstrap in a consumer repository; planning is read-only and edits require approval of the plan.'
---

# Bootstrap Adoption For A Consumer

Follow [the shared AI policy](../../instructions/core-policy.instructions.md).

The available reference checkout is a consumer, not the bootstrap source, and
does not contain the sync or audit tools. Managed adoption requires a separate
bootstrap checkout; report missing tools and stop rather than inventing a
manifest or claiming that managed synchronization is available.

## Use And Boundaries

- Use for an explicitly requested initial adoption of the bootstrap in a consumer repository. For a consumer that already has `bootstrap-manifest.json`, use [bootstrap-update](../bootstrap-update/SKILL.md) instead.
- Planning is read-only. Do not edit consumer files until the user approves a file-by-file plan; approval covers only the listed changes.
- Do not assume that the consumer uses the example profile, CMake, Conan, a particular test framework, or a particular branch policy. Select no profile unless its assumptions match the consumer.
- Never stage, commit, switch branches, replace consumer `.github/`, `.ai/`, `Agents.md`, `build.md`, or `docs/` wholesale, or discard changes unless explicitly requested.

## Procedure

1. Inspect the consumer repository read-only. Identify project type, language standards, build and package tools, test and analysis commands, assistant customization files, documentation layout, and any local changes.
2. Ask focused questions only for facts that cannot be established from repository files, especially undocumented build commands, intended profile choice, and which local instructions are canonical.
3. From the bootstrap checkout, review `README.md`, `AGENTS.md.example`, `BUILD.md.example`, `profiles/README.md`, and the selected profile.
4. Run `python scripts/audit_consumer.py <consumer-root> --json` from the bootstrap checkout when available. Treat its output as advisory findings and verify each against the consumer repository.
5. Produce a file-by-file adoption plan. For each item, state whether it is required, optional, or not applicable, and how local customization will be preserved. When the consumer wants catalog-managed updates, propose `scripts/sync_bootstrap.py install` with the exact categories and profile; it writes `bootstrap-manifest.json` and never overwrites existing files.
6. Show the plan and stop for explicit approval.
7. After approval, apply only the agreed changes. Keep one project-wide guide, preserve required metadata in agent, instruction, prompt, and skill files, and keep `docs/` structure proportional to its content. Never copy example facts into live instructions without replacing them with verified project facts. If a local rule conflicts with the bootstrap, preserve the local rule and ask before changing it.
8. Run the consumer's documented checks and the consumer audit. Report failures or unavailable checks without hiding them.

## Output

Report the consumer facts established, questions asked and answers, the file-by-file plan and approval state, changed and skipped files, selected profile or why none was selected, exact commands and results, and unresolved decisions. Do not broaden agent authority or weaken the consumer's existing authorization rules without explicit approval.
