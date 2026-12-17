---
description: "Use when planning, writing, reviewing, or diagnosing unit, integration, acceptance, or end-to-end tests."
applyTo: ["**/test/**", "**/tests/**", "**/*_test.cpp", "**/*_tests.cpp"]
---

# Testing

For test commands, see [build.md](../../build.md). This file covers agent-specific conventions for writing and organizing tests.

## Development Workflow

- Define feature-level acceptance tests before implementation when the project uses them.
- If the project does not use BDD or scenario files, record the equivalent acceptance mechanism.
- Assign test ownership and sequencing according to the repository's workflow.
- Use test-first development when the project has adopted it; otherwise add or update suitable tests alongside behavior changes.
- Follow the repository's commit policy for grouping implementation and tests.

## Unit And Integration Tests

- Document the actual test framework, file placement, and naming conventions.
- Describe custom helpers and fixtures where relevant.
- Document real integration, end-to-end, hardware, fuzz, or scripted test mechanisms.

## Test Selection Rules

- `build.md` must distinguish mandatory checks from optional or expensive suites.
- Do not weaken assertions, delete failing tests, or reclassify mandatory suites without approval.
- Quarantine flaky tests only with explicit documentation and user approval.

Framework-specific rules belong in an optional profile unless they apply to every consumer.
