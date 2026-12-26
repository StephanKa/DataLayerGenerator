# Build Guide

## Prerequisites

- CMake 4.3 or later
- A C++23-capable compiler
- Python 3.9 or later with `Flask`, `jinja2`, `jsonschema`, and `PyYAML`
- Conan 2.x for C++ dependencies

Install ``uv`` and create the project virtual environment:

```powershell
uv venv
uv pip install --python .venv\Scripts\python.exe -r src\generator\requirements.txt
```

With `ENABLE_VENV=OFF` (the default), CMake checks the selected Python
interpreter for generator dependencies and does not install into it. Pass
`-DPython_EXECUTABLE=<path-to-python>` to select the environment. With
`ENABLE_VENV=ON`, CMake creates a build-local virtual environment and installs
the generator requirements there using uv.

For a containerized development environment, build the existing Docker dev
image or open the repository in VS Code's development container.

The Dockerfile provides separate CI and development targets. The development
target includes CMake, GCC/Clang tooling, cppcheck, clang-tidy, IWYU,
ccache, Doxygen, uv, and Conan. The dev-container configuration declares
VS Code C++/CMake/Python extensions. The container runs as the `dev` user.

Install project dependencies before configuring a normal host build:

```powershell
conan install . --build=missing
```

## Install And Consume

Install the CMake package without examples or tests:

```powershell
cmake -S . -B build/install -DBUILD_EXAMPLES=OFF -DENABLE_TESTING=OFF
cmake --install build/install --prefix C:/local/DataLayerGenerator
```

Consumer projects can locate it and link the header-only target:

```cmake
find_package(DataLayerGenerator CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE DataLayerGenerator::DataLayerGenerator)
```

Create a Conan package from the repository with:

```powershell
conan create . --build=missing
```

The Conan options `with_fmt` and `with_file_persistence` control the matching
`USE_FMT` and `USE_FILE_PERSISTENCE` compile definitions exported to consumers.
Catch2 is a test-only Conan requirement selected by host builds with
`ENABLE_TESTING=ON`; package consumers do not inherit it.

The Conan package also has an explicit test package. `conan create` builds a
separate consumer that uses `generate_datalayer()`, compiles a small model, and
runs the consumer executable when the host can execute it.

## CI And Static Analysis

Pushes and pull requests run host C++ builds and tests on GCC 14, Clang 21,
and MSVC 2022, plus GCC ARM Cortex-M4 builds. Python generator tests, formatting
and repository checks, Docker image builds, and the Conan package/consumer are
separate jobs.
The Conan consumer job covers the default package, a minimal no-`fmt`/no-persistence
variant, and a variant with all optional server adapters enabled.

The static-analysis job enables cppcheck, clang-tidy, and include-what-you-use.
Its workflow job is marked `continue-on-error`; static-analysis findings are
advisory and do not by themselves fail the required build/test status. The
analyzer options can also be enabled locally with `ENABLE_CPPCHECK`,
`ENABLE_CLANG_TIDY`, and `ENABLE_INCLUDE_WHAT_YOU_USE`.

The coverage job runs the Python generator tests and native C++ suite with
coverage enabled. Its Python and C++ summaries appear in the GitHub Actions job
summary; detailed HTML reports and the C++ Cobertura XML report are available
as the `coverage-reports` artifact. The job uses pinned, CI-only `coverage.py`
and `gcovr` tools.

## List Presets

```powershell
cmake --list-presets
cmake --build --list-presets
ctest --list-presets
```

Top-level presets include GCC, Clang, Windows/MSVC or MinGW, and ARM Cortex-M4 configurations. Use a preset that matches an installed compiler.

## Host Build

Linux GCC example:

```bash
cmake --preset gcc-14-debug
cmake --build --preset gcc-14-debug
ctest --preset gcc-14-debug --output-on-failure
```

Windows MSVC example:

```powershell
cmake --preset windows-2022-debug
cmake --build --preset windows-2022-debug
ctest --preset windows-2022-debug --output-on-failure
```

To build a single Catch2 target after configuration:

```powershell
cmake --build build/debug/windows-2022-debug --target datapoints_tests
ctest --test-dir build/debug/windows-2022-debug --output-on-failure -R "^datapoints\."
```

Adjust the build directory to the selected preset. `cmake --preset <name>` prints the configured binary directory.

## Benchmarks

The optional `datapoints_benchmark` target uses Google Benchmark to measure direct datapoint reads and runtime dispatcher lookup for early, late, and unknown IDs. It is independent of the Catch2 suite and fetches Google Benchmark only when enabled:

```powershell
cmake -S . -B build/benchmark -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF -DENABLE_TESTING=OFF -DENABLE_BENCHMARKS=ON
cmake --build build/benchmark --config Release --target datapoints_benchmark
.\build\benchmark\test\benchmark\Release\datapoints_benchmark.exe
```

The executable reports the following cases:

| Benchmark | What it measures |
|---|---|
| `directRead` | A direct `test()` read. This is the type-safe named access baseline and does not perform ID lookup. |
| `dispatchedRead/16388` | Lookup of `test`, the first datapoint in the first group. |
| `dispatchedRead/16390` | Lookup of the legacy ID for `test`. |
| `dispatchedRead/20484` | Lookup of `testSecond`, in the second group. |
| `dispatchedRead/32770` | Lookup of `Dp2`, a readable datapoint near the end of the fixture. |
| `dispatchedRead/4294967295` | A missing ID, which exercises a complete unsuccessful lookup. |

`dispatchedRead` reads the ID through a volatile variable, prevents the result from being optimized away, and clobbers memory after each iteration. Runtime dispatch uses a generated two-level FKS perfect hash over every current and legacy ID, so both successful and missing lookup take $O(1)$ time independent of datapoint declaration order. The constexpr table needs no heap or runtime initialization, but consumes ROM; use production-like model sizes to evaluate code size, ROM usage, and timing on the target.

Run benchmarks in a Release build on the target hardware. The checked-in model is a small smoke fixture; generate a representative larger model before drawing conclusions about dispatch scaling.

## Persistence Fuzzing

The optional `journal_backend_fuzz` target uses Clang libFuzzer with AddressSanitizer and
UndefinedBehaviorSanitizer to exercise arbitrary journal slots and validly framed records with
mutated payloads. It requires a native Clang build and file-persistence support; it does not require
Catch2:

```bash
cmake -S . -B build/fuzz -G Ninja \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=Debug \
  -DENABLE_TESTING=OFF \
  -DENABLE_FMT=OFF \
  -DENABLE_FILE_PERSISTENCE=ON \
  -DENABLE_FUZZING=ON
cmake --build build/fuzz --target journal_backend_fuzz
./build/fuzz/test/fuzz/journal_backend_fuzz -max_total_time=30 -timeout=2 -max_len=900
```

Use the corpus argument supported by libFuzzer to retain interesting inputs across runs. Fuzzing is
for host validation only; the fuzz target and sanitizer runtime are not part of embedded builds.

The CI job runs this target for a bounded 30-second smoke session on Clang 21. Longer campaigns can
reuse a local corpus and increase `-max_total_time`.

## Generator Checks

Validate a model without writing generated files:

```powershell
python src/generator/generator.py `
  --model_dir src/model `
  --out_dir build `
  --template_dir src/template `
  --schema_dir src/generator `
  --validate-only
```

Use `--check` instead to verify generated outputs, or `--dry-run` to list pending changes without
writing files. `--check` returns status 1 when an expected output is missing or differs.

Compare a candidate model against a baseline and fail CI on incompatible public model changes:

```powershell
python src/generator/compatibilityReport.py `
  --previous-model path/to/baseline-model `
  --current-model src/model `
  --schema-dir src/generator `
  --output build/model-compatibility.json `
  --fail-on-breaking
```

The report checks datapoint IDs, types, array shape, access, migration permission, group persistence,
and generated struct, enum, and alias definitions. New model elements and version changes are
reported as compatible changes. The CI workflow compares pull requests with their base commit and
pushes with the preceding commit.

Generate artifacts directly outside CMake:

```powershell
python src/generator/generator.py `
  --model_dir src/model `
  --out_dir build `
  --template_dir src/template `
  --schema_dir src/generator `
  --module_name datalayer_example
```

## Local Model Editor

The optional Flask editor manages groups, datapoints, structs, enums, and alias types in a local
browser UI. It uses the installed generator requirements and binds to `127.0.0.1` by default:

```powershell
.\.venv\Scripts\python.exe src\generator\model_editor.py --model-dir src\model
```

Open `http://127.0.0.1:5000`. Use `--port <port>` to select another port. The editor accepts and
writes only the canonical JSON layout: `groups.json`, `datapoints.json`, `structs.json`,
`enums.json`, `types.json`, `processors.json`, and optional schema metadata in `model.json`.
Use the generator directly for YAML or custom split-file models.

The editor supports a 100-edit in-memory undo/redo history, live validation, and ZIP import/export.
Imports replace the unsaved model only after validation; use Save to write the files. Exports contain
the current model, including unsaved edits. Unversioned models remain unversioned when saved.

Run the focused editor API tests with:

```powershell
.\.venv\Scripts\python.exe test\python\testModelEditor.py
```

Run the IPO processor validator tests with:

```powershell
.\.venv\Scripts\python.exe test\python\testProcessorValidator.py
```

These tests cover valid manual/on-change processors, manual defaults,
WRITE_ONLY inputs, READ_ONLY outputs, and output-to-input dependency cycles.

## AI-Assisted Development

The repository includes detailed AI role contracts under `.ai/agents/` and
discovery entry points under `.github/agents/`. Shared rules are under
`.github/instructions/`, with focused procedures under `.github/skills/`.
These workflows are opt-in: requirements and implementation reviews have
separate approval boundaries, and `Agents.md` documents the repository-specific
stop conditions. They do not change build or release behavior.

## Python Wheel

Build the generated Python extension as a wheel with CMake as the single build authority:

```powershell
uv pip install --python .venv\Scripts\python.exe build
Push-Location datalayer_example
uv build
uv pip install --python ..\.venv\Scripts\python.exe --force-reinstall .\dist\datalayer_example-0.0.1-*.whl
Pop-Location
```

The wheel configures CMake with ``ENABLE_PYBIND11=ON`` and installs the generated extension. Use
``-DPYBIND11_DISABLE_EXTRAS=ON`` for faster development builds when configuring CMake directly.

After installation, the generated module exposes model structs and static datapoint accessors:

```python
import datalayer_example as dl

dl.Test.set(42)
print(dl.Test.get())

temperature = dl.Temperature(2350, 23.5)
dl.Test4.set(temperature)

dl.Arraytest2.set([1, 2, 3, 4, 5, 6, 7, 8, 9, 10])
print(dl.Arraytest2.get())
```

Generated names are based on the datapoints in the input model. Use ``dir(dl)`` to inspect a custom
model's extension. Set ``-DPYBIND11_MODULE_NAME=my_datalayer`` when configuring CMake to select a
different import name.

## Feature Options

Pass feature options while configuring, or define them in a CMake user preset:

```powershell
cmake --preset windows-2022-debug `
  -DENABLE_FILE_PERSISTENCE=ON `
  -DENABLE_FMT=ON `
  -DENABLE_PYBIND11=ON
```

Common options are `ENABLE_TESTING`, `ENABLE_DOCS`, `ENABLE_FILE_PERSISTENCE`, `ENABLE_FMT`, `ENABLE_PYBIND11`, `ENABLE_FUZZING`, and the sanitizer options in `cmake/Options.cmake`.
The dependency-free server bridges are independently enabled with `ENABLE_OPCUA_ADAPTER`,
`ENABLE_COAP_ADAPTER`, and `ENABLE_REST_JSON_ADAPTER`; all default to `OFF`.

## ARM Cross Build

Configure the ARM preset after installing the required Cortex-M GCC toolchain:

```bash
cmake --preset gcc-arm-release
cmake --build --preset gcc-arm-release
```

Cross builds do not build or run the host Catch2 tests.

## Documentation

The CMake documentation target uses Sphinx and Doxygen. Install the Python packages required by the docs:

```powershell
uv pip install --python .venv\Scripts\python.exe sphinx sphinx-rtd-theme breathe sphinx-copybutton sphinxcontrib-mermaid
```

With Doxygen available on `PATH`, configure and build the documentation:

```powershell
cmake -S . -B build\docs -DDOCS_ONLY=ON -DENABLE_DOCS=ON "-DPython_EXECUTABLE=$PWD\.venv\Scripts\python.exe" "-DSPHINX_BUILD_EXECUTABLE=$PWD\.venv\Scripts\sphinx-build.exe"
cmake --build build\docs --config Debug --target Sphinx
```

Doxygen generates XML from the framework headers; Sphinx writes HTML to
`build\docs\docs\sphinx`. Mermaid diagrams in the HTML use a CDN by default.

## Formatting and Pre-commit

Install the repository hooks once:

```powershell
pre-commit install
```

Run all checks before committing:

```powershell
pre-commit run --all-files
```

The hooks format C++ with `clang-format`, validate Python and JSON, and run Python style upgrades. Re-stage any files modified by the hooks before committing.
