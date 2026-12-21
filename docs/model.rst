Model File Reference
====================

The data model is described in JSON (or YAML) files placed in a single directory.  All files in the
directory are merged before validation, so you can split the model across as many files as you like.
The section keys are ``Groups``, ``Datapoints``, ``Processors``, ``Structs``, ``Enums``, and ``Types``.

Schema Version And Migration
----------------------------

Versioned models declare the integer ``SchemaVersion`` in the root ``model.json``:

.. code-block:: json

   {"SchemaVersion": 1}

Version 1 is supported. Unversioned models remain readable as legacy models; unsupported versions
and version declarations in other files are rejected. This schema version is separate from the
group and datapoint persistence versions. Validation checks every section entry, so malformed
legacy entries previously skipped by the schema must be corrected before migration.

To upgrade an unversioned model without changing it, copy its JSON and YAML inputs to a new or
empty directory outside the source directory:

.. code-block:: bash

   python src/generator/migrate_model.py --model-dir path/to/legacy --out-dir path/to/upgraded

The command validates the source, preserves input paths and formats, and adds version 1 metadata.
If the legacy root ``model.json`` already contains model sections, those sections are retained.
The editor requires a metadata-only ``model.json`` and canonical JSON section files; use the
generator for other layouts. Saving a legacy model in the editor does not implicitly upgrade it.

groups.json
-----------

Defines one or more **groups**.  Each datapoint belongs to exactly one group.  A group carries a
``baseId`` — the base address for the ID space — and a ``version`` used by the serialization layer.

.. code-block:: json

   {
     "Groups": [
       {
         "name":        "DefaultGroup",
         "persistence": "None",
         "baseId":      "0x4000",
         "version":     "1.0.1",
         "description": "Default group with no persistence."
       },
       {
         "name":        "CyclicGroup",
         "persistence": "Cyclic",
         "baseId":      "0x5000",
         "version":     "2.0.0",
         "description": "Group persisted cyclically to external memory."
       }
     ]
   }

.. list-table::
   :header-rows: 1
   :widths: 20 15 65

   * - Field
     - Required
     - Description
   * - ``name``
     - Yes
     - Unique group name.  Used as the C++ variable name in the generated header.
   * - ``baseId``
     - Yes
     - Base address (hex string or integer).  All datapoint IDs in this group are offset from here.
   * - ``version``
     - Yes
     - Semantic version string ``"major.minor.build"`` used for deserialization version checks.
   * - ``persistence``
     - No
     - One of ``"None"`` (default), ``"Cyclic"``, ``"OnWrite"``.
   * - ``allowUpgrade``
     - No
     - Whether deserialization accepts a stored group version older than the model's version.
       Defaults to ``false``.
   * - ``description``
     - No
     - Human-readable description (informational only).
   * - ``maxPayloadBytes``
     - No
     - Non-negative portable payload-RAM budget for this group. The generated header asserts the
       sum of its datapoint value sizes does not exceed this limit.

Memory Budgets
--------------

Use ``maxPayloadBytes`` to keep a group within its model-level payload budget:

.. code-block:: json

  {
    "name": "CyclicGroup",
    "persistence": "Cyclic",
    "baseId": "0x5000",
    "version": "2.0.0",
    "maxPayloadBytes": 256
  }

The assertion counts each stored value, including all array elements, but excludes DataLayer
bookkeeping. Configure the board-specific full object budget in the consuming CMake target when
you also want to include the four observer callback/context slots stored by every ``DataPoint``:

.. code-block:: cmake

  target_compile_definitions(my_firmware PRIVATE DATALAYER_MAX_OBJECT_BYTES=1024)

The generated header asserts this total across all generated datapoints. Both checks are
compile-time only and add no runtime memory or execution cost.

For a detailed target-ABI report, inspect ``DataLayer::Model::datapointLayouts`` and
``DataLayer::Model::groupLayouts`` in the generated header. They expose object RAM, value
initialization flash, alignment, and persistence bytes for each datapoint and group. Persistence
costs are zero for non-persisted groups; persisted groups include the actual file and record header
types used by the serializer.

datapoints.json
---------------

Defines the individual **datapoints**.

Every datapoint has a group-relative ``id``. Keep that ID stable while the datapoint
remains in the same group: the group base ID and this offset together determine its
global ID. IDs must be unique within a group. If an ID must change, list the old
group-relative ID in ``renamedFrom`` so generated lookup and dispatch continue to
recognize it. This does not migrate persisted value bytes.

The datapoint ``version`` identifies the persisted value format. Increase it when
that format changes. If omitted, the generator assigns ``"0.0.0"``. During restore,
an older stored datapoint version is accepted only when its ``allowUpgrade`` is true
and any group-version upgrade is also allowed. A migration callback is used only
when the stored payload size differs from the current value; it must convert those
bytes and report whether conversion succeeded. ``renamedFrom`` handles old IDs,
while ``allowUpgrade`` and ``migration`` handle persisted-version upgrades.

**Basic scalar**

.. code-block:: json

   {
     "Datapoints": [
       {
         "name": "supplyVoltage",
         "group": "DefaultGroup",
         "id": 20,
         "type": "float",
         "default": 12.0,
         "access": "READ_ONLY",
         "description": "Measured supply voltage."
       }
     ]
   }

**Array**

Set ``arraySize`` to a positive element count. The current generator accepts a
single element value as an array default and repeats it for each element; it does
not currently render a list-valued JSON default. This example omits ``default``:

.. code-block:: json

   {
     "Datapoints": [
       {
         "name": "samples",
         "group": "DefaultGroup",
         "id": 21,
         "type": "int32_t",
         "arraySize": 4,
         "access": "READ_WRITE",
         "version": "1.0.0"
       }
     ]
   }

**Struct**

Use an object whose keys match the struct fields. For nested structs, use nested
objects, as in the ``Environment`` and ``Temperature`` definitions in ``structs.json``:

.. code-block:: json

   {
     "Datapoints": [
       {
         "name": "environment",
         "group": "DefaultGroup",
         "id": 22,
         "type": "Environment",
         "default": {
           "internal": { "value": 21.5, "raw": 215 },
           "external": { "value": 18.0, "raw": 180 }
         },
         "access": "READ_WRITE",
         "version": "1.0.0"
       }
     ]
   }

**Migration**

When a persisted value changes size, opt in to restoring an older datapoint version
and name a callback. The callback declaration is generated in
``DataLayer::Migration``; the application supplies its definition:

.. code-block:: json

   {
     "Datapoints": [
       {
         "name": "temperature",
         "group": "CyclicGroup",
         "id": 23,
         "type": "Temperature",
         "default": { "value": 20.0, "raw": 200 },
         "access": "READ_WRITE",
         "version": "2.0.0",
         "allowUpgrade": true,
         "migration": "migrateTemperature"
       }
     ]
   }

.. code-block:: cpp

   namespace DataLayer::Migration
   {
       bool migrateTemperature(
           const Version& sourceVersion,
           std::span<const std::byte> source,
           std::span<std::byte> destination) noexcept;
   }

.. list-table::
   :header-rows: 1
   :widths: 20 15 65

   * - Field
     - Required
     - Description
   * - ``name``
     - Yes
     - Unique fully qualified name across the model. When ``namespace`` is set, the name is
       ``namespace::name``; otherwise it is just ``name``.
   * - ``group``
     - Yes
     - Name of the group this datapoint belongs to.
   * - ``id``
     - Yes
     - Offset from the group's ``baseId``.  Must be unique within the group.
   * - ``type``
     - Yes
     - One of the C++ base types (``int32_t``, ``float``, ``bool``, …), a defined struct name,
       enum name, or alias type name.
   * - ``access``
     - Yes
     - ``"READ_ONLY"``, ``"WRITE_ONLY"``, or ``"READ_WRITE"``.
   * - ``version``
     - No
     - Semantic version ``"major.minor.build"`` of the persisted datapoint value. Defaults to
       ``"0.0.0"``.
   * - ``namespace``
     - No
     - C++ namespace for the generated global variable. Defaults to the empty namespace.
   * - ``description``
     - No
     - Human-readable description. Defaults to no description.
   * - ``default``
     - No
     - Explicit initial value. Without it, the generated datapoint uses value-initialization.
       Struct values use objects with one key per field; nested structs use nested objects.
       For arrays, the current generator repeats one element default to fill the array.
   * - ``arraySize``
     - No
     - Positive array element count. If omitted, the datapoint is scalar (internal size ``0``).
   * - ``renamedFrom``
     - No
     - Prior group-relative numeric IDs. Defaults to ``[]``; generated lookup and dispatch accept
       these IDs for the datapoint.
   * - ``allowUpgrade``
     - No
     - Whether persistence restore may accept an older datapoint version. Defaults to ``false``.
       Group-version upgrades are controlled separately by the group's ``allowUpgrade`` field.
   * - ``migration``
     - No
     - Name of an application-defined byte-level C++ callback. Defaults to no callback; it is
       called for an allowed datapoint upgrade only when the stored payload size differs.

**VS Code authoring**

Repository settings associate ``datapoints.json`` with
``src/generator/datapoints.schema.json`` for JSON completion and validation. In a
``datapoints.json`` file, use ``dlg-datapoint`` for a scalar, ``dlg-array`` for an
array, ``dlg-struct-datapoint`` for a struct, or ``dlg-migration`` for a persistence
migration snippet.

Model Evolution
---------------

Use ``renamedFrom`` when a datapoint moves to a new group-relative ID. It preserves old-ID
lookup and dispatch; it does not change the datapoint version or convert stored values:

.. code-block:: json

   {
     "Datapoints": [
       {
         "name": "temperature",
         "group": "CyclicGroup",
         "id": 12,
         "renamedFrom": [4],
         "type": "int32_t",
         "access": "READ_WRITE",
         "version": "1.0.0"
       }
     ]
   }

For a persisted format change, increase ``version``. If the new value has a different
size and older values should still restore, set ``allowUpgrade`` to ``true`` and provide
``migration``. The callback receives the stored version, source bytes, and destination
bytes. It must write the converted destination and return ``false`` if it cannot migrate
the supplied bytes. For equal-size payloads, an allowed older version is restored
directly; the migration callback is not called.

processors.json
---------------

Defines optional input-process-output declarations. Processors are generated only when consumers
enable ``-DENABLE_IPO_PROCESSORS=ON``. The processor's application function remains application-owned:
the generator declares it in ``DataLayer::Ipo::Application`` and does not impose a scheduler, task,
or allocation strategy.

.. code-block:: json

   {
     "Processors": [
       {
         "name": "TemperatureControl",
         "function": "updateTemperatureControl",
         "inputs": ["Plant::setpoint", "Plant::measuredTemperature"],
         "outputs": ["Plant::heaterCommand"],
         "execution": "on_change"
       }
     ]
   }

``name`` and ``function`` must be unique C++ identifiers. ``inputs`` and ``outputs`` use generated
datapoint names, including ``namespace::name`` when applicable. Inputs must not be ``WRITE_ONLY``;
outputs must not be ``READ_ONLY``; a datapoint cannot be both for the same processor. The generator
also rejects duplicate references and cycles in the graph formed when one processor output feeds
another processor input.

``execution`` defaults to ``"manual"``. A manual processor exposes ``process()`` only; call it at a
known point in the application's control loop. An ``"on_change"`` processor also exposes
``initialize()`` and ``processIfChanged()``. Call ``initialize()`` once during startup and check its
return value: it registers one existing allocation-free observer per input and can fail if an input's
observer capacity is already exhausted. Input writes only mark the processor dirty;
``processIfChanged()`` invokes the application function once and returns ``true`` when work ran.

Semantic validation rejects processors with duplicate or invalid C++ names/functions, unknown or
duplicated datapoint references, a datapoint used as both input and output, WRITE_ONLY inputs,
READ_ONLY outputs, unsupported execution modes, and cycles in the output-to-input dependency graph.
The focused ``test/python/testProcessorValidator.py`` suite covers the default execution mode,
on-change declarations, access violations, and cycle rejection.

.. code-block:: cpp

   void DataLayer::Ipo::Application::updateTemperatureControl() noexcept
   {
       const auto setpoint = Plant::setpoint();
       const auto measured = Plant::measuredTemperature();
       std::ignore = Plant::heaterCommand.set(calculateCommand(setpoint, measured));
   }

   bool initializeControl()
   {
       return DataLayer::Ipo::TemperatureControl::initialize();
   }

   void controlLoop()
   {
       DataLayer::Ipo::TemperatureControl::processIfChanged();
   }

The dirty flag is deliberately not synchronized. The application owns task, interrupt, and lock
policy: call ``processIfChanged()`` from one scheduling context, protect concurrent input writes as
required by the target, and avoid declaring outputs that indirectly cause input writes. Processors
do not run inline in a datapoint callback, so transactional input batches can complete before the
next scheduled processing pass.

structs.json
------------

Defines custom **struct types** that can be used as datapoint types.  Structs can contain scalar
fields or other struct fields (nested structs).

.. code-block:: json

   {
     "Structs": [
       {
         "name": "Temperature",
         "parameter": [
           { "value": "float" },
           { "raw":   "uint32_t" }
         ]
       },
       {
         "name": "Environment",
         "parameter": [
           { "internal": "Temperature" },
           { "external": "Temperature" }
         ]
       }
     ]
   }

enums.json
----------

Defines custom **enum types**.  Two modes:

**Auto-ID** (``"autoId": true``) — values assigned starting at 0:

.. code-block:: json

   {
     "Enums": [
       {
         "name":   "Status",
         "type":   "uint32_t",
         "values": ["Booting", "Starting", "Finished"],
         "autoId": true
       }
     ]
   }

**Explicit values** (``"autoId": false``) — each entry is a ``{ "EnumeratorName": intValue }`` object:

.. code-block:: json

   {
     "Enums": [
       {
         "name":   "ErrorStates",
         "type":   "uint32_t",
         "autoId": false,
         "values": [
           { "None": 0 }, { "Info": 1 }, { "Warn": 4 },
           { "Error": 5 }, { "Critical": 9 }, { "Fatal": 10 }
         ]
       }
     ]
   }

For every generated enum ``Example``, the generated header also declares a ``constexpr``
``std::array`` named ``ExampleRange``. It contains the declared enumerators in generated order and
can be iterated directly. This includes explicitly assigned, non-consecutive values:

.. code-block:: cpp

   for (const auto status : StatusRange)
   {
     // Use status.
   }

types.json
----------

Defines **alias types** — thin wrappers around a base type with optional compile-time range bounds.

.. code-block:: json

   {
     "Types": [
       {
         "name": "AliasTypeUint32t",
         "type": "uint32_t",
         "min":  100,
         "max":  200
       },
       {
         "name": "AliasTypeFloat",
         "type": "float"
       }
     ]
   }

Structured Alias Validation
---------------------------

Alias types can add validation evaluated by the same ``DataLayer::Detail::checkValue`` path used by
direct datapoint writes, group mappings, dispatchers, and transactional updates. A rejected write
does not modify the stored value and returns the relevant ``RangeCheck`` result.

Numeric integer aliases support ``min``, ``max``, a positive ``step`` anchored at ``min``, and an
``allowedValues`` list. ``step`` is intentionally restricted to integer aliases because exact
floating-point step arithmetic is not reliable in C++23 constant evaluation.

.. code-block:: json

   {
     "name": "FanPercent",
     "type": "uint8_t",
     "min": 0,
     "max": 100,
     "step": 5,
     "allowedValues": [0, 25, 50, 75, 100]
   }

``std::string_view`` aliases support ``minLength``, ``maxLength``, ``allowedValues``, and a
constexpr glob ``pattern``. ``?`` matches one character and ``*`` matches zero or more characters;
this deliberately avoids a runtime regular-expression dependency.

.. code-block:: json

   {
     "name": "DeviceLabel",
     "type": "std::string_view",
     "minLength": 3,
     "maxLength": 12,
     "pattern": "DEV-????"
   }

The returned validation errors are ``underflow``, ``overflow``, ``stepMismatch``, ``notAllowed``,
``lengthUnderflow``, ``lengthOverflow``, and ``patternMismatch``. All rule metadata and allowed
value lists are generated as ``constexpr`` objects; glob matching is constexpr when the input is.

When ``"min"`` and ``"max"`` are present, :cpp:func:`DataLayer::Detail::checkValue` enforces the range
on every ``set()`` call and returns :cpp:enum:`DataLayer::Detail::RangeCheck`:

- ``underflow`` if the value is below ``min``
- ``overflow`` if the value is above ``max``
- ``ok`` if within range

VS Code Schema Validation
-------------------------

Associate the bundled ``src/generator/schema.json`` with model files in the workspace settings to
get completion and validation diagnostics while editing. Create or update ``.vscode/settings.json``
in the repository root:

.. code-block:: json

   {
     "json.schemas": [
       {
         "fileMatch": ["/src/model/*.json"],
         "url": "./src/generator/schema.json"
       }
     ],
     "yaml.schemas": {
       "./src/generator/schema.json": ["src/model/*.yaml", "src/model/*.yml"]
     }
   }

JSON Schema support is built into VS Code. For YAML model files, install the `YAML extension by
Red Hat <https://marketplace.visualstudio.com/items?itemName=redhat.vscode-yaml>`_. Adjust the
``fileMatch`` patterns when the model directory is elsewhere. Do not add a ``$schema`` property to
model files: the generator validates top-level keys strictly, and the editor association keeps that
metadata out of the model.

YAML Support
------------

All model files can be written in YAML instead of JSON.  The generator accepts any mix of ``.json``
and ``.yaml`` / ``.yml`` files in the model directory.  Use ``--convert`` to convert an existing JSON
model to YAML.
