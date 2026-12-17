---
description: "Use when changing or diagnosing build systems, dependencies, compiler settings, static analysis, CI, or developer tooling."
applyTo: ["CMakeLists.txt", "**/CMakeLists.txt", "**/*.cmake", "cmake/**", "conanfile.py", "conanfile.txt", "vcpkg.json", "vcpkg-configuration.json", "**/vcpkg.json", "**/vcpkg-configuration.json"]
---

# Build And Dependencies

For general build instructions, see [build.md](../../build.md). This file covers agent-specific knowledge beyond the general build procedure.

## Source Of Truth

- `build.md` is authoritative for exact configure, build, test, and analysis commands.
- Record durable build rules and guardrails here; keep command details in `build.md`.

## Build System Expectations

- Prefer reproducible commands that work in a clean checkout.
- If the project uses CMake, keep `compile_commands.json` available for tooling whenever practical.
- Document which presets, configurations, or generators are canonical.
- Follow [the shared AI policy](core-policy.instructions.md) before materially changing targets, custom commands, package managers, generators, or developer workflows.

## Static Analysis And Sanitizers

- Keep analysis and sanitizer configuration aligned with supported compilers and platforms.
- Document why a check is disabled; do not disable checks to get a green run without user approval.
- Report unavailable sanitizer or coverage support rather than silently skipping it.

## Dependency Changes

- New third-party dependencies require explicit user review under [the shared AI policy](core-policy.instructions.md).
- Treat dependency upgrades as behavior changes unless proven otherwise; note compatibility and migration risk.
- Do not switch package managers or mix acquisition strategies opportunistically.

Tool-specific rules belong in an optional profile unless they apply to every consumer.
