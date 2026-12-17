# Architecture Specification Reference

The checked-in JSON architecture spec is the user-approved source of truth. Use [the schema](architecture.schema.json) and [example](architecture.example.json). The `architecture-spec` skill describes how an agent collaborates with the user; this page defines fields, evidence, and command behavior.

## Spec format

- `schema_version` must be `1`.
- Each `components` entry has a unique lowercase `id`, a `description`, repository-relative POSIX path `paths`, optional `public_headers` patterns, CMake target names in `cmake_targets`, and per-component `external_dependencies` allowlists. External names may be exact values or simple trailing-star prefixes.
- `dependencies` declare an allowed direction from the dependent component (`from`) to the component it depends on (`to`). `via` is `link`, `include`, or `both`; every edge needs a human-readable `reason`.
- `data_flows` record `from`, `to`, `data`, `mode` (`sync`, `async`, or `queue`), `thread_boundary`, and `ownership`. Optional EARS requirement IDs and an ADR reference provide traceability. The checker validates references and required fields, but does not inspect code to prove a flow exists.
- `policy.unmapped_severity` defaults to `error`; it can be set to `warning`. `policy.unresolved_include_allowlist` accepts exact include names or simple trailing-star prefixes such as `vendor/*`; component-level `external_dependencies` also allow matching include names for that component.

The standard-library checker validates the schema's structural constraints. The published JSON Schema is provided for editor validation; the runtime does not require a JSON Schema package.

## Prepare CMake evidence

The CMake File API query must exist before configuring the build. With a CMake generator that emits `compile_commands.json`:

```powershell
New-Item -ItemType Directory -Force build\.cmake\api\v1\query
New-Item -ItemType File -Force build\.cmake\api\v1\query\codemodel-v2
cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

Configure again after changing the query or build configuration. The checker reads the newest File API reply under `build/.cmake/api/v1/reply/` and `build/compile_commands.json`. It does not configure or modify the build. If the selected generator does not produce `compile_commands.json`, the dependency gate is unavailable; do not treat that as a pass.

## Run

```powershell
python .github/skills/architecture-spec/tools/check.py docs/architecture.json `
  --build-dir build `
  --json-report architecture-report.json `
  --markdown-report architecture-report.md
```

The spec, build directory, and an explicit `--compile-commands` path are resolved relative to `--root` when given as relative paths. Report and generated-view paths are resolved from the current working directory. Reports are optional and created exclusively; existing files are not overwritten. The checker prints a Markdown summary in all cases.

Generate and check a derived view:

```powershell
python .github/skills/architecture-spec/tools/check.py docs/architecture.json `
  --build-dir build `
  --render docs/architecture-overview.md
python .github/skills/architecture-spec/tools/check.py docs/architecture.json `
  --build-dir build `
  --check-render docs/architecture-overview.md
```

Both operations still require current CMake and compile database evidence because they run the complete checker.

## Dependency evidence and limitations

- The File API target dependency graph is used to find cross-component CMake target dependencies. CMake does not label every target dependency as a link-only edge, so findings report target dependency edges, not proof that a particular symbol is linked.
- The include scan starts from compile-database translation units, follows resolved project headers, and recognizes literal `#include` directives (including conditional ones). It uses the compile entry's `-I`, `-isystem`, `/I`, and `-iquote` directories plus the including file's directory for quoted includes.
- Unresolved includes fail unless allowlisted. Includes of generated files and compiler-specific include paths may need a reviewed allowlist. Macro-generated include names are not recognized.
- Only CMake targets explicitly assigned in `cmake_targets` are mapped. Project C++ source files and source-bearing targets without component ownership are reported according to `unmapped_severity`.
- Cross-component includes must use a header matching the destination component's `public_headers`. Standard and external headers outside the project root do not create component edges.
- A cycle in observed component dependencies is an error. Declared edges not seen in the current evidence are warnings.
- The scan does not evaluate preprocessor conditions, C++ imports/modules, generated include contents, runtime calls, data-flow behavior, or ownership correctness.

## Exit codes

| Code | Meaning |
| --- | --- |
| `0` | No error-severity dependency findings |
| `1` | At least one dependency or mapping violation |
| `2` | Invalid spec, missing evidence, malformed CMake/compile data, unreadable source, or output error |

Warnings, including unused declarations, do not fail the check. Unresolved includes are errors unless explicitly allowlisted. No result is a substitute for user approval or architectural review.

## Quality-scale approval evidence

The `quality` category adds two Silver rules:

- `architecture-approval` is a human review with `architecture_spec`, `spec_sha256`, and `approval_status` fields. `approval_status` must be `approved`, and the hash must match the spec bytes. Approval remains applicable across commits only while that exact file content is unchanged.
- `architecture-dependencies` is a configured command that runs the checker. Configure it using an argument array and a timeout as for other command rules.

Example dependency rule:

```json
{
  "status": "done",
  "command": {
    "argv": [
      "python",
      ".github/skills/architecture-spec/tools/check.py",
      "docs/architecture.json",
      "--build-dir",
      "build",
      "--check-render",
      "docs/architecture-overview.md"
    ],
    "cwd": ".",
    "timeout_seconds": 120
  }
}
```

Use the project's documented Python launcher and actual spec/build/view paths. The quality-scale checker invokes the configured argument vector directly, without shell expansion.

Example approval record:

```json
{
  "reviewer": "project owner",
  "scope": "whole application",
  "revision": "revision reviewed",
  "reference": "explicit user approval reference",
  "architecture_spec": "docs/architecture.json",
  "spec_sha256": "SHA256_OF_EXACT_SPEC_BYTES",
  "approval_status": "approved"
}
```

Any spec edit invalidates the approval, even when the change appears editorial. Re-render the Markdown view and obtain fresh explicit approval before recording the new hash.
