---
description: "Use when adding tests or validating generator, CTest, and cross-compilation changes."
---

# Testing

Follow [core testing guidance](core-testing.instructions.md), `Agents.md`, and [build.md](../../build.md).

- Generator and validator tests live under `test/python/`; generated-model C++ tests use Catch2 under `test/catch2/`.
- Select the smallest relevant tests first, then the applicable CMake test preset.
- Generated-output changes require both generator checks and a representative Catch2 target.
- Persistence changes require malformed-input, corruption, version, and recovery coverage.
- Cross-compiling configurations do not run the normal host suites; report unavailable platform validation.
- Do not weaken assertions or disable tests to make a change pass.
