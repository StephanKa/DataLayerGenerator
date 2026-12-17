---
description: "Use for changes involving build configuration, dependencies, generated files, or public interfaces."
---

# C++ AI Guardrails

Follow [the shared AI policy](core-policy.instructions.md) and `Agents.md`.

- Treat public headers, model schema and semantic validators, generator templates, feature gates, CMake presets, Conan packaging, CI, and ARM toolchains as high-impact surfaces.
- Preserve optional dependencies and embedded-friendly behavior. Do not silently change feature defaults, warning policies, test selection, or package interfaces.
- Change source models, schemas, validators, or templates rather than files generated under build directories.
- Keep a changed model field consistent across schema, validators, templates, tests, and `docs/model.rst`.
- Use documented checks; report missing tools and unavailable platform validation explicitly.
