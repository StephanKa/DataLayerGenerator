Project Architecture
====================

This diagram describes the current source and build boundaries, not a proposed
redesign. Arrows are labelled with their relationship; they do not all represent
runtime dependencies.

.. mermaid::

   flowchart LR
       subgraph generation["Model authoring and generation (Python)"]
           editor["Optional local model editor<br/>Flask"]
           model["Model files<br/>JSON or YAML"]
           schema["Schema and semantic validators"]
           generator["Generator<br/>generator.py"]
           templates["Jinja2 templates<br/>src/template"]
           editor -->|edits canonical JSON| model
           model -->|input| generator
           schema -->|validates model| generator
           templates -->|rendered by| generator
       end

       subgraph output["Generated build artifacts"]
           header["datalayer.h<br/>model-specific C++"]
           formatter["formatter.h"]
           binding["pythonBinding.cpp"]
       end

       subgraph cpp["C++ consumption"]
           framework["Header-only framework<br/>src/include"]
           application["Host or embedded<br/>C++ consumer"]
           extension["Optional pybind11<br/>extension"]
           python["Python consumer"]
       end

       generator -->|generates| header
       generator -->|generates| formatter
       generator -->|generates| binding
       header -->|includes and uses| framework
       application -->|includes| header
       application -->|links interface target| framework
       binding -->|compiled into| extension
       extension -->|uses| header
       extension -->|links interface target| framework
       python -->|imports| extension

Generation and consumption
--------------------------

The generator loads model sections, validates them against ``schema.json`` and
semantic validators, then renders templates. The generated ``datalayer.h``
defines model-specific types, group mappings, and ``constinit`` datapoints using
the public framework headers. Consumers link the CMake interface target
``DataLayerGenerator::DataLayerGenerator`` and include the generated header.
``generate_datalayer()`` wires generation and include paths to a consumer target.

The optional editor shares generator validation and writes canonical JSON model
files; the generator also accepts YAML and custom split-file layouts. Generation
also produces formatter and Python binding source files; their presence alone
does not enable those integrations. See :doc:`generator` and :doc:`model`.

Optional and modernization boundaries
-------------------------------------

* The base C++ framework is header-only; Python and Jinja2 are generation-time
  tools, not dependencies of an application using the generated headers.
* ``ENABLE_FMT`` enables fmt integration, and ``ENABLE_FILE_PERSISTENCE`` enables
  file persistence. Transactional updates, trace hooks, and IPO processor
  wrappers have separate feature gates. These are off by default.
* ``ENABLE_PYBIND11`` builds the generated binding as a Python extension on
  non-cross builds. It is separate from the base C++ consumer.
* MQTT and CAN adapter headers provide interfaces for application-supplied
  clients or drivers; they do not select a networking stack. See :doc:`transport`.

These are existing seams for modernization, not commitments to introduce new
layers or dependencies. Changes to model fields, generated public interfaces,
feature gates, persistence formats, or package targets require explicit review.
