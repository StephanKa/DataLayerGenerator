---
description: "Use when designing or reviewing C++ module boundaries, dependencies, or architectural constraints."
applyTo: ["**/*.h", "**/*.hpp", "**/*.cpp", "**/*.cc", "**/*.cxx"]
---

# Architecture

Follow [the project architecture](architecture.instructions.md) and [the shared AI policy](core-policy.instructions.md).

- Keep the base headers usable without mandatory Python, fmt, MQTT, CAN, or file-persistence dependencies.
- Preserve the configured feature gates and review public interface, persistence, and dependency-direction changes explicitly.
- When a user has approved an architecture specification, treat it as the declared contract; never change it merely to make a checker pass.
- Do not infer new subsystem boundaries or approval from the existing code.
