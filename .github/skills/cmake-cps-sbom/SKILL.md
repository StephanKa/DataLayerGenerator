---
name: cmake-cps-sbom
description: 'Audit CMake dependency resolution and modernize package exports for CPS or SBOM generation, including version-aware validation.'
---

# CMake CPS and SBOM

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) and the target repository's build and dependency guidance.

Use this workflow when auditing CMake package dependencies, adding Common Package Specification (CPS) metadata, generating a Software Bill of Materials (SBOM), or modernizing existing package exports.

## Use And Boundaries

- Use for CMake dependency-resolution audits, CPS metadata, SBOM generation, or package-export modernization.
- Do not use for general CMake build failures or unrelated CI/tooling work; route those to the Toolsmith.
- This workflow does not authorize changes to dependencies, package metadata, presets, or CI. Obtain explicit approval before editing those surfaces; experimental activation must remain separately opt-in and approved.

## Procedure

1. **Inspect the project.** Read its `cmake_minimum_required()`, `project()`, CMake files, presets, build guide, install/export rules, dependency manifests, toolchain configuration, and current worktree. Follow its documented configure and install workflow; do not change package managers.
2. **Detect capabilities.** Record the running CMake version with `cmake --version` (or `cmake --version=json-v1` when supported). Check the command, variable, property, CPS search behavior, SBOM format, and experimental status in documentation for that exact version. Use the installed `cmake --help-*` output and that version's release notes or `Help/dev/experimental.rst` where available. Mark each capability stable, experimental, or unavailable; do not rely on a moving `latest` page or a remembered version table as proof.
3. **Audit dependencies.** Enumerate each `find_package()` call and report its requested version/components, constraints, and observed resolution path: CPS file, Config package, Find module, or unresolved. Use configure diagnostics such as `--debug-find-pkg` when appropriate and identify the actual package file or imported targets where possible. Record uncertainty when the current build cannot establish provenance. Inspect Conan/vcpkg manifests and toolchain use, but do not assume they provide CPS metadata or complete SBOM dependency data.
4. **Audit exports.** Check which targets and public headers are installed and exported, their namespaces and interface properties, transitive dependency declarations, version/compatibility metadata, and authoritative SPDX license data. Check for unsupported interface generator expressions and other documented CPS/SBOM limitations. Do not require a wholesale file-set or packaging redesign when a smaller compatible export change is sufficient.
5. **Propose the change.** Present the findings and a scoped diff before editing. Wait for explicit approval for CMake, preset, package metadata, dependency, or CI changes. Keep existing `*Config.cmake` exports. Do not raise `cmake_minimum_required()` without explicit approval.
6. **Modernize compatibly.** Make new CPS/SBOM paths opt-in and guard them with the minimum version that documents each feature. Keep older supported configurations working. If documentation marks a required feature experimental, use it only after explicit user authorization; obtain the exact identifier from that version's `Help/dev/experimental.rst`. Never guess or commit an experimental identifier as a project default. Prefer an explicitly selected preset/cache value where the documented gate requires one.
7. **Validate artifacts and consumers.** Configure and build using the repository's normal workflow, install to a temporary prefix, and inspect the resulting `.cps` and SBOM files. Check package identity, exported targets, dependency representation, version data, and licenses against authoritative project data. Build a minimal consumer using `find_package()` and the exported target; test the existing Config-package path too. Verify that disabling the opt-in features preserves the existing build and install behavior. Do not claim completeness for dependencies the generated artifact or available tooling cannot observe.

## Output

Report:

- CMake version and a stable/experimental/unavailable capability summary for each requested feature.
- A dependency audit showing the observed resolution path and any unresolved provenance.
- Export gaps, proposed changes, and compatibility effects.
- Generated artifact paths and the results of install and consumer checks.
- SBOM coverage limits, missing authoritative metadata, and checks that could not run.
