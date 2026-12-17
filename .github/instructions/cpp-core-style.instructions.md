---
description: "Use when writing or reviewing C++ source and headers. Covers portable style, ownership, includes, and error handling."
applyTo: ["**/*.h", "**/*.hpp", "**/*.cpp", "**/*.cc", "**/*.cxx"]
---

# C++ Code Style

## Baseline

Follow [Jason Turner's C++ best practices](https://github.com/lefticus/cppbestpractices) as a reference baseline. Use these rules unless a repository-specific instruction says otherwise.

## Tools And Workflow

- Use a standard build system, package manager, and CI from day one.
- Enable strong warnings and static analysis in the normal workflow.
- Treat warnings as errors when supported.
- Export compile commands when LLVM-based tools need them.
- Use include-what-you-use when supported.

## Style Priorities

- Be consistent above all; follow the naming convention enforced by the repository.
- Prefer self-documenting code. Use comments for intent, invariants, lifetime assumptions, and non-obvious trade-offs.
- Keep public header changes high-impact and review-sensitive.
- Avoid style changes that conflict with automated formatting or naming checks.
- Make widespread naming changes intentional and repository-wide.

## Formatting And Naming

- Use `clang-format` as the source of truth for C++ formatting.
- Prefer standard-conforming C++ and avoid compiler extensions unless the project explicitly opts into them.
- Use `nullptr`, braces for blocks, and consistent include guards or `#pragma once`.
- Follow naming conventions already established by the target repository and its formatter or linter.
- Do not start identifiers with `_`.

## Safety And Correctness

- Use `const` where appropriate and prefer brace initialization when it improves safety or prevents narrowing.
- Initialize members in initializer lists; use C++-style casts.
- Avoid side effects inside `assert()`; use `override` and `final` where they express intent.
- Avoid typeless interfaces when a stronger standard type exists.
- Prefer value semantics when appropriate. Use references or non-owning pointers for observation only; make ownership explicit.
- Prefer standard containers and smart pointers over raw owning pointers and C arrays.
- Keep namespace boundaries aligned with project structure; avoid broad `using namespace` directives in headers.

## Includes, Portability, And Performance

- Prefer forward declarations and avoid unnecessary includes.
- Use `""` for local includes and `<>` for system includes.
- Prefer portable standard-library facilities when suitable; avoid unnecessary global or static state.
- Treat `shared_ptr` like shared mutable state, not as a default ownership model.
- Profile before optimizing. Prefer simple code, reduce unnecessary temporaries, and minimize needless `shared_ptr` copies.

## Error Handling

- Use the error model established by the target repository or surrounding layer.
- Do not mix exceptions, status codes, and custom result types casually.
- Keep the strategy consistent across the affected module.

Project-specific conventions belong in a separate adopted profile overlay.
