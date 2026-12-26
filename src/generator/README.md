# DataLayerGenerator Python Tools

This directory contains the JSON/YAML model generator, semantic validators, and the local Flask
model editor. The canonical model reference is in `../../docs/model.rst`; the project build guide is
in `../../build.md`.

## Install

From the repository root, install the declared Python dependencies:

```powershell
uv venv
uv pip install --python .venv\Scripts\python.exe -r src\generator\requirements.txt
```

## Generate Or Validate

Validate a model without writing generated files:

```powershell
.\.venv\Scripts\python.exe src\generator\generator.py `
  --model_dir src\model `
  --out_dir build `
  --template_dir src\template `
  --schema_dir src\generator `
  --validate-only
```

Remove `--validate-only` to generate C++ headers, formatter support, optional Python bindings, and model
documentation. Generation also writes ``generated/doc/model-metadata.json`` for host tools,
``generated/doc/model-footprint.json`` for packed value and dispatcher estimates, and
``generated/test/modelTests.h`` with Catch2 test vectors for IDs, legacy IDs, access permissions,
serialization sizes, type range boundaries, and group persistence metadata. Model directories can
contain JSON, YAML, or a mix of both; the generator merges all supported files before schema and
semantic validation.

Use `--check` to compare all expected generated files without writing; it exits with status 1 when
files are missing or differ. Use `--dry-run` to list each file as `create`, `update`, or `unchanged`
without writing. Normal generation preserves unchanged files and their timestamps. These modes do
not remove or report unrelated output files. The former validation-only `--check` is now
`--validate-only`.

## Model Compatibility Report

Compare a current model to a validated baseline before releasing a model update:

```powershell
.\.venv\Scripts\python.exe src\generator\compatibilityReport.py `
  --previous-model path\to\previous-model `
  --current-model src\model `
  --schema-dir src\generator `
  --output build\compatibility-report.json `
  --fail-on-breaking
```

The JSON report lists breaking group, datapoint, and generated type changes plus compatible
additions, retained legacy IDs, and version changes. The ``--fail-on-breaking`` option is suitable for
pre-release checks and CI.

## Local Model Editor

Start the browser editor for a canonical JSON model directory:

```powershell
.\.venv\Scripts\python.exe src\generator\model_editor.py --model-dir src\model
```

Open `http://127.0.0.1:5000`. The editor validates changes before saving and writes atomically, but
it intentionally supports only `groups.json`, `datapoints.json`, `structs.json`, `enums.json`, and
`types.json`. Use `generator.py` directly for YAML or custom split-file layouts.

The editor's analysis pane updates for unsaved edits. It displays group ID ranges and collisions,
portable payload estimates against `maxPayloadBytes`, migration callback inventory, and navigable
group/type/datapoint references, and compatibility changes against the last saved model. **Preview
header** validates the current model and renders `datalayer.h` in memory without writing generated files.

## Tests

Run the local editor API tests with:

```powershell
.\.venv\Scripts\python.exe test\python\testModelEditor.py
```

Run the remaining generator and validator tests through the project's configured test workflow in
`../../build.md`.
