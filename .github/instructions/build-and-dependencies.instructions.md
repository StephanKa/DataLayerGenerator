---
description: "Use when configuring, building, testing, or changing dependency and preset workflows."
---

# Build And Dependencies

Follow [core build guidance](core-build-and-dependencies.instructions.md) and [build.md](../../build.md) for actual commands.

- `CMakePresets.json` includes platform presets under `cmake/presets/`; retain existing preset names and feature defaults unless a change is approved.
- Conan 2 is the documented C++ dependency manager. The generator uses Python dependencies; do not make them mandatory for base-header consumers.
- Keep CMake options, Conan options, generated files, and installed package behavior consistent when their interfaces change.
- Validate the relevant host or cross-compilation configuration. Host tests do not establish ARM behavior.
- Ask before changing package managers, acquisition paths, supported platforms, or public build interfaces.
