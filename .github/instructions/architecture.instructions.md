---
description: "Use when changing the framework, generator, build targets, or cross-compilation boundaries."
---

# Project Architecture

Apply [core architecture guidance](core-architecture.instructions.md) and the project constraints in `Agents.md`.

- `src/include/` contains the public header-only framework.
- `src/generator/` loads and validates models and provides the local model editor.
- `src/template/` contains Jinja2 templates for generated headers and bindings.
- `src/model/` contains an example input model; `test/catch2/` and `test/python/` cover generated C++ and the generator.
- `cmake/` contains build modules, presets, packaging helpers, and ARM toolchains.

Preserve generated globals, compile-time access control, and embedded-friendly dependencies. Change generator inputs and templates, not generated build outputs. Public headers, model fields, serialization formats, feature gates, and installed package interfaces require particular care.
