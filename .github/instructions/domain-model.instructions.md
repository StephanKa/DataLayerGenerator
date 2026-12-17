---
description: "Use when changing data layer models, validation, generated code, persistence, or protocol behavior."
---

# Domain Model

- Model definitions drive validation and generation of data layer headers and bindings.
- A model field is a public API: update schema, semantic validation, templates, tests, and `docs/model.rst` together.
- The local editor writes only the canonical JSON layout; validate before atomic writes and reject unsupported split-file layouts.
- Keep the local editor loopback-bound by default; non-loopback binding is an explicit user choice.
- Preserve feature-gated persistence and generated compile-time access control.
