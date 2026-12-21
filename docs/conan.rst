Packaging & Integration
=======================

This page covers how to consume DataLayerGenerator as a **Conan package** and how to integrate the
code generator into your own CMake project.

Installing the Package from Source
------------------------------------

.. code-block:: bash

   # From the repository root
   conan create . --build=missing

This installs ``datalayer-generator/0.0.1`` into your local Conan cache.

The create step uses an explicit test package to build a separate C++ consumer,
generate a small model through ``generate_datalayer()``, compile it, and run the
consumer executable on supported host platforms.

Conan Options
-------------

.. list-table::
   :header-rows: 1
   :widths: 30 15 55

   * - Option
     - Default
     - Description
   * - ``with_fmt``
     - ``True``
     - Require ``fmt`` and propagate ``-DUSE_FMT`` to consumers.
   * - ``with_file_persistence``
     - ``True``
     - Propagate ``-DUSE_FILE_PERSISTENCE`` to consumers.
   * - ``with_opcua_adapter``
     - ``False``
     - Enable the OPC UA server bridge and propagate ``-DUSE_OPCUA_ADAPTER``.
   * - ``with_coap_adapter``
     - ``False``
     - Enable the CoAP server bridge and propagate ``-DUSE_COAP_ADAPTER``.
   * - ``with_rest_json_adapter``
     - ``False``
     - Enable the REST/JSON server bridge and propagate ``-DUSE_REST_JSON_ADAPTER``.
   * - ``with_tests``
     - ``False``
     - Add Catch2 only for project test builds. It is not a consumer runtime requirement.

Example ``conanfile.txt`` for a consumer project:

.. code-block:: ini

   [requires]
   datalayer-generator/0.0.1

   [options]
   datalayer-generator/*:with_fmt=True
   datalayer-generator/*:with_file_persistence=False

   [generators]
   CMakeDeps
   CMakeToolchain

CMake Integration for Consumers
---------------------------------

After running ``conan install`` the ``DataLayerGeneratorHelpers.cmake`` module is injected
automatically.  Use ``find_package`` and the ``generate_datalayer()`` function:

.. code-block:: cmake

   cmake_minimum_required(VERSION 4.3)
   project(MyApp LANGUAGES CXX)

   find_package(DataLayerGenerator REQUIRED)

   add_executable(my_app main.cpp)
   target_link_libraries(my_app PRIVATE DataLayerGenerator::DataLayerGenerator)

   # Run generator.py at build time from your own model directory
   generate_datalayer(my_app
       MODEL_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/model
       OUT_DIR     ${CMAKE_CURRENT_BINARY_DIR}
       MODULE_NAME my_python_module   # optional, for pybind11
   )

The ``generate_datalayer()`` function:

- Finds the Python interpreter.
- Adds an ``add_custom_command`` that runs ``generator.py`` when model files change (stamp-file based
  — no unnecessary reruns).
- Adds ``<out_dir>/generated/include`` and ``<out_dir>/generated`` to the target's include path.

The ``DataLayerGenerator::DataLayerGenerator`` INTERFACE target:

- Adds ``src/include/`` (the framework headers) to the consumer's include path.
- The repository's CMake project configures C++23; the shipped headers are consumed as an interface target.
- Propagates the corresponding ``USE_*`` defines when Conan feature options are enabled. The
  optional protocol bridges require application-provided stacks and codecs; see
  :doc:`transport` for their boundaries.

Building the Documentation
---------------------------

The docs target requires Doxygen and Sphinx.  Enable it by uncommenting
``ADD_SUBDIRECTORY(docs)`` in the root ``CMakeLists.txt`` and install the Python dependencies:

.. code-block:: bash

  uv venv
  uv pip install --python .venv/bin/python sphinx sphinx-rtd-theme breathe sphinx-copybutton sphinxcontrib-mermaid

Then build:

.. code-block:: bash

   cmake --build build --target Sphinx

The HTML output is written to ``<build>/docs/sphinx/``.

Cross-Compilation (ARM Cortex-M4)
----------------------------------

The project includes a GCC ARM Cortex-M4 toolchain in ``cmake/arm-cortex-gnu/``.  When
``CMAKE_CROSSCOMPILING`` is set (e.g. via ``CMakePresets.json`` or a ``-DCMAKE_TOOLCHAIN_FILE``):

- The build switches to ``embedded.cpp`` as the entry point.
- The linker script ``src/linkerscript/linkerScript.ld`` is applied.
- ``.elf``, ``.bin``, and ``.hex`` artefacts are produced in ``install/``.
- Tests are skipped.
- Only ``fmt`` is required by Conan (``catch2`` and ``pybind11`` are excluded on ``armv7``).
