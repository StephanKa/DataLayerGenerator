---
name: architecture-spec
description: 'Define, approve, and check a user-owned architecture specification and dependency boundaries.'
---

# Architecture Specification

Follow the [shared AI policy](../../instructions/core-policy.instructions.md) and [architecture instructions](../../instructions/architecture.instructions.md).

## Use And Boundaries

- Use when the user asks to define, update, approve, or check a checked-in architecture specification.
- The user decides components, dependency edges, data flows, and exceptions. Do not infer a desired architecture from existing code.
- A draft, review, or successful checker run is not user approval. Record approval only after the user explicitly approves the exact spec content.
- Never edit the specification or its allowlists merely to make the implementation pass. Report the evidence and propose a spec change for user review.
- The checker is deterministic structural evidence, not proof of good architecture. Data flows are validated and rendered but are not compared with code.
- The checker executes no build command and does not create CMake query files, configure projects, or install dependencies.

## Workflow

1. Establish the project root, architecture spec path, CMake build directory, and the build's `compile_commands.json`. Read the existing architecture, build instructions, and component structure.
2. Ask the user to decide unresolved boundaries, dependencies, public headers, data-flow details, unresolved include policy, and whether unmapped code is an error or warning.
3. Draft the JSON from `architecture.example.json` and validate it with the checker. The JSON is authoritative; `--render` creates a Markdown/Mermaid view from it.
4. Present the proposed JSON and generated view to the user. Do not record approval until the user explicitly approves the exact spec. Store the SHA-256 and approval in the human-review evidence format in `README.md`.
5. Run the dependency check only when authorized. Missing File API or compile database evidence is an operational error, not a pass.
6. Report the spec hash, component and dependency findings, unresolved evidence, advisory data flows, checks run, and any proposed architecture changes.

## Output

Return the spec path and hash, user approval status, exact checker command and result, dependency findings by evidence source, unresolved includes or unmapped sources, and the advisory status of data-flow declarations. Do not claim approval or a passing quality gate when evidence is missing.
