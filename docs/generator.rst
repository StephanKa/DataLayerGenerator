Code Generator
==============

The Python generator lives in ``src/generator/`` and is the entry point for turning model files into
C++ headers and Python bindings.

Requirements
------------

Python ≥ 3.9 and the following packages (also in ``src/generator/requirements.txt``):

.. code-block:: text

   jinja2
   jsonschema
   pyyaml

Install with:

.. code-block:: bash

  uv venv
  uv pip install --python .venv/bin/python -r src/generator/requirements.txt

Invocation
----------

.. code-block:: bash

   python src/generator/generator.py \
     --model_dir   src/model \
     --out_dir     build/ \
     --template_dir src/template \
     --schema_dir   src/generator \
     --module_name  my_module        # optional pybind11 module name

Arguments:

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Argument
     - Description
   * - ``--model_dir``
     - Directory containing the JSON / YAML model files (``groups.json``, ``datapoints.json``, etc.)
   * - ``--out_dir``
     - Root output directory.  Generated files go into ``<out_dir>/generated/``.
   * - ``--template_dir``
     - Directory with the Jinja2 ``.jinja2`` template files.
   * - ``--schema_dir``
     - Directory containing ``schema.json`` for model validation.
   * - ``--module_name``
     - Name of the generated pybind11 Python module (default: ``datalayer_example``).
   * - ``--convert``
     - Convert JSON model files to YAML (Python ≥ 3.9: ``--convert`` / ``--no-convert``).
   * - ``--check``
     - Render and compare expected output files without writing. Exit with status 1 if any are missing
       or differ; status 0 means they match.
   * - ``--dry-run``
     - Report each expected file as ``create``, ``update``, or ``unchanged`` without writing; differences
       alone do not cause failure.
   * - ``--validate-only``
     - Validate the model and print a JSON summary without rendering or writing generated files.

``--check``, ``--dry-run``, and ``--validate-only`` are mutually exclusive. ``--check`` previously
performed validation only; use ``--validate-only`` to retain that behavior. Both comparison modes
inspect the files listed below, but do not report or remove unrelated files in the output directory.
Normal generation writes only files whose bytes have changed, preserving unchanged file timestamps.

Local Model Editor
------------------

The optional browser editor manages canonical JSON models. It accepts section files
``groups.json``, ``datapoints.json``, ``structs.json``, ``enums.json``, ``types.json``,
``processors.json``, and optional metadata-only ``model.json``. Use the generator directly for
custom split-file or YAML models.

.. code-block:: bash

   python src/generator/model_editor.py --model-dir src/model

Open ``http://127.0.0.1:5000``. The default binding is loopback; ``--host`` explicitly chooses
another interface, and ``--port`` chooses the port. Flask is included in the generator requirements.

The editor validates completed edits live and keeps up to 100 undo/redo snapshots in memory until
reload. ZIP export includes the current unsaved model in canonical JSON files. ZIP import validates
the archive before replacing unsaved state, and changes reach disk only after a validated Save.
Imports are limited to 8 MiB uncompressed (9 MiB uploaded); legacy exports omit ``model.json``.
Legacy models remain unversioned on Save. The analysis pane shows ID collisions, payload estimates,
migrations, references, and compatibility changes since the last save; Preview header renders the
validated header without writing output.

Output Files
------------

All files are written under ``<out_dir>/generated/``:

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - File
     - Content
   * - ``include/datalayer.h``
     - Main generated header — group infos, custom types, enums, structs, and all ``constinit``
       datapoint globals.
   * - ``include/formatter.h``
     - ``fmt::formatter<>`` specializations for all generated structs and enums
       (only when ``ENABLE_FMT`` is set).
   * - ``datalayer_example/pythonBinding.cpp``
     - pybind11 module source. CMake compiles it when ``ENABLE_PYBIND11`` is set.
   * - ``datalayer_example/rtt.py``
     - PyLink client that decodes the optional SEGGER RTT datapoint frame protocol for this model.
   * - ``doc/overview.plantuml``
     - PlantUML class diagram source for the generated data model, including groups, namespaces,
       datapoint metadata, enums, structs, custom types, and their relationships.
   * - ``doc/overview.csv``
     - CSV listing all datapoints: ID, name, type, access, group, version.
   * - ``doc/model.rst``
     - Human-readable model reference with datapoints, access rights, and types. The project Sphinx
       build also generates this reference for ``src/model``.
   * - ``doc/model-metadata.json``
     - Machine-readable catalog of groups, global datapoint IDs, legacy IDs, types, access, versions,
       enums, structs, aliases, model counts, and the model fingerprint.
   * - ``doc/model-footprint.json``
     - Target-independent packed value-size estimates, unresolved value types, and raw dispatcher
       table field sizes. The estimates exclude C++ ABI padding and runtime object overhead.
   * - ``test/modelTests.h``
     - Catch2 vectors derived from group persistence and versions, current and legacy datapoint IDs,
       access permissions, serialization sizes, and alias range boundaries.

C++ Model Introspection
-----------------------

``include/datalayer.h`` exposes a constexpr catalog in ``DataLayer::Model``. ``groups`` and
``datapoints`` are ``std::array`` instances that can be iterated at compile time or runtime without
parsing generated C++ names. Group descriptors contain the group name, base ID, version, persistence,
and upgrade flag. Datapoint descriptors contain names, group, type label, relative and global IDs,
legacy global IDs, version, access, and array size.

``findGroup(name)`` and ``findDatapoint(global_id)`` provide constexpr lookup helpers. Datapoint lookup
accepts both current and legacy global IDs.

``fingerprint`` is a deterministic 64-bit value formed from the canonical compatibility metadata by
truncating SHA-256 to its first 64 bits. The same value is written to ``model-metadata.json`` as
``modelFingerprint.value``. Firmware, persisted-data tooling, and external clients can compare this
value before exchanging model-dependent data. Declaration order does not affect the fingerprint.

``datapointLayouts`` and ``groupLayouts`` provide compile-time memory reports. Each entry contains RAM
object bytes, initial-value flash bytes, alignment, and serialized persistence bytes. RAM, alignment,
and persistence values use ``sizeof`` and ``alignof`` and therefore match the target ABI. Flash bytes
are a portable estimate of the value initialization payload; use the final linker map for exact flash
occupancy after zero-initialization, section placement, and linker optimizations.

``model-footprint.json`` is generated before target compilation and is useful to compare model shapes
without claiming a target-specific ABI. Its packed-value and dispatcher field-byte totals exclude
padding. Use ``DataLayer::Model::datapointLayouts`` and ``groupLayouts`` from the compiled model for
target-specific datapoint/group sizes, and the final linker map for actual binary occupancy.

Model Compatibility
-------------------

``compatibilityReport.py`` compares a current model with a validated baseline and writes a JSON report.
It identifies breaking group removals, base-ID or persistence changes, datapoint ID/group/type/array
shape changes, removed access or upgrade permission, and changed or removed generated structs, enums,
and aliases. It also records compatible additions, retained legacy IDs, and version changes. Add
``--fail-on-breaking`` to return a non-zero status when the report contains breaking changes; CI
compares each pull request with its base commit and each push with the preceding commit.

.. code-block:: bash

   python src/generator/compatibilityReport.py \
     --previous-model path/to/previous-model \
     --current-model src/model \
     --schema-dir src/generator \
     --output build/compatibility-report.json \
     --fail-on-breaking

CMake Integration
-----------------

The generator is wired into CMake via a custom target.  When building the project directly:

.. code-block:: cmake

   # In src/CMakeLists.txt (already set up)
   add_custom_command(OUTPUT "${_GEN_STAMP}" ...)
   add_custom_target(GenerateDataLayer DEPENDS "${_GEN_STAMP}")
   add_dependencies(DatalayerGeneratorExample GenerateDataLayer)

When consuming the library as a Conan package the ``generate_datalayer()`` CMake function from
``DataLayerGeneratorHelpers.cmake`` provides the same capability:

.. code-block:: cmake

   find_package(DataLayerGenerator REQUIRED)
   add_executable(my_app main.cpp)
   target_link_libraries(my_app PRIVATE DataLayerGenerator::DataLayerGenerator)
   generate_datalayer(my_app
       MODEL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/model
       OUT_DIR   ${CMAKE_CURRENT_BINARY_DIR}
   )

See :doc:`conan` for the full consumer workflow.

Validation
----------

The generator validates model files in two passes:

1. **JSON Schema validation** — ``schema.json`` checks structural correctness (required fields,
   allowed values for ``"access"``, ``"persistence"``, etc.).
2. **Semantic validation** — Python validators in ``validators.py`` check cross-references:

   - Every datapoint ``"group"`` must refer to a group defined in ``Groups``.
   - Every datapoint ``"type"`` must be a base type, a defined struct, enum, or alias type.
   - Duplicate names and duplicate IDs within a group are rejected.
   - Alias types with both ``"min"`` and ``"max"`` must satisfy ``min < max``.
   - A datapoint's ``"renamedFrom"`` IDs cannot repeat each other or its current ID.
   - Processor names and application functions must be unique valid C++ identifiers.
   - Processor execution must be ``"manual"`` or ``"on_change"``; omitted execution
     defaults to ``"manual"``.
   - Processor input/output references must exist, must not be duplicated or share a
     datapoint within one processor, and must respect READ_ONLY/WRITE_ONLY access.
   - Output-to-input dependency graphs must not contain cycles.

The focused ``test/python/testProcessorValidator.py`` suite verifies successful
manual/default and on-change declarations, rejection of WRITE_ONLY inputs and
READ_ONLY outputs, and rejection of processor dependency cycles. The same
``processor_validator`` function is used by normal model loading and unsaved
model analysis in the local editor.

Templates
---------

Three Jinja2 templates drive code generation:

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Template
     - Output
   * - ``datalayer.h.jinja2``
     - ``include/datalayer.h`` — the main generated C++ header.
   * - ``customFormatter.h.jinja2``
     - ``include/formatter.h`` — ``fmt`` formatters for structs and enums.
   * - ``pythonBinding.jinja2``
     - ``datalayer_example/pythonBinding.cpp`` — pybind11 module source.
   * - ``rtt.py.jinja2``
     - ``datalayer_example/rtt.py`` — optional SEGGER RTT/PyLink reader and model-specific decoder map.
