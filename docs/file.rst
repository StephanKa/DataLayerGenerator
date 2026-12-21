File Persistence (Serialization)
================================

When the project is built with ``-DENABLE_FILE_PERSISTENCE=ON`` (compiles with ``-DUSE_FILE_PERSISTENCE``),
the serialization layer in ``serialization.h`` is available.  It provides binary file I/O for entire
groups with group- and datapoint-level version validation.

Format and Integrity
--------------------

Persistence writes ``DLG2`` records and reads both ``DLG2`` and legacy ``DLG1`` records. The
``DLG2`` header contains the group ID and version, record length, journal sequence, and separate
CRC32 checksums for the header fields and record bytes. Each datapoint is stored as an ID-tagged,
versioned, length-delimited record. Unknown records can be skipped. Legacy ``DLG1`` protects the
record bytes but not the header. CRC32 detects accidental corruption; it does not authenticate data.
The format uses native C++ object representations and is not portable across incompatible ABIs or
byte orders.

The reader rejects unsupported versions, invalid record bounds, records larger than 16 MiB, checksum
failures, and records written for another group. It validates and stages all matching values before
updating any datapoints. A failed restore therefore leaves datapoints unchanged, provided migration
callbacks have no application side effects. Successful assignments notify observers individually;
observers must not assume that all other values have already been assigned.

The file backend writes a sibling ``.tmp`` file and replaces the target without first deleting it.
If replacement fails, it reports failure and preserves the existing target. This does not guarantee
power-loss durability: stream close and rename do not establish device or directory synchronization.
The file backend does not keep a previous generation for recovery from later corruption. Applications
must serialize concurrent access to the same target and temporary path.

Enabling Persistence
--------------------

Set ``"persistence"`` in ``groups.json``:

.. code-block:: json

   {
     "name": "CyclicGroup",
     "persistence": "Cyclic",
     "baseId": "0x5000",
     "version": "2.0.0"
   }

Allowed values: ``"None"`` (default), ``"Cyclic"``, ``"OnWrite"``.

The generated ``GroupDataPointMapping`` exposes two methods when  ``USE_FILE_PERSISTENCE`` is defined:

.. code-block:: cpp

   SerializationStatus CyclicGroup.serializeGroup("data/cyclic.bin");
   SerializationStatus CyclicGroup.deserializeGroup("data/cyclic.bin");

Custom Storage Backends
-----------------------

``serializeGroup`` and ``deserializeGroup`` also accept a caller-owned storage backend. This retains
the same ``DLG2`` bytes and validation behavior while allowing EEPROM, flash-slot, or application
storage implementations. A backend must provide these methods:

.. code-block:: cpp

   struct StorageBackend
   {
       bool write(std::span<const std::byte> bytes);
       std::optional<size_t> size() const;
       bool read(std::span<std::byte> destination) const;
   };

``write`` should make the supplied record set available atomically according to the backend's medium.
The optional journal adapter below implements rotation for a suitable application device. Ordinary
backends report failures as ``InvalidFormat``; they may additionally expose
``SerializationError error() const`` to report a more specific failure.

.. code-block:: cpp

   EepromBackend eeprom{ /* application-owned device and address */ };
   auto written = CyclicGroup.serializeGroup(eeprom);
   auto restored = CyclicGroup.deserializeGroup(eeprom);

Rotating Slot Journal
---------------------

Include ``journalBackend.h`` and provide a device with these operations:

.. code-block:: cpp

   struct Device
   {
       bool read(size_t slot, size_t offset, std::span<std::byte> bytes) const;
       bool erase(size_t slot);
       bool program(size_t slot, size_t offset, std::span<const std::byte> bytes);
       bool flush();
   };

   Device device;
   DataLayer::Persistence::JournalBackend<Device, 4, 4096> journal{device};
   auto written = CyclicGroup.serializeGroup(journal);
   auto restored = CyclicGroup.deserializeGroup(journal);

The template arguments specify at least two slots and their size in bytes. Each slot must be an
independently erasable unit, initially erased to all ``0xff``. The application supplies the device,
geometry, appropriate alignment handling, and exclusive access. ``flush`` must make all preceding
erase or program operations durable and ordered before subsequent operations. A four-byte program at
slot offset zero must atomically commit the marker, even across power loss. Devices that cannot meet
these requirements must not use this adapter without an appropriate translation layer.

The adapter rotates slots, verifies the envelope and record before programming the commit marker,
and selects the highest intact sequence on restore. Corrupt or incomplete slots are skipped; a newer
intact record with an unsupported format or incompatible group/datapoint version is reported rather
than rolled back. Device operation failures report ``StorageFailure``. A failure at or after marker
programming can leave the new record committed even when the write reports failure. The adapter
does not provide synchronization, bad-block management, or hardware durability beyond the device
contract. It has been exercised with a simulated device, not qualified for a particular medium.

Version-Aware Upgrade
---------------------

Each group carries a ``Version { major, minor, build }`` and each datapoint carries its own version.
During deserialization:

1. The stored group version is compared to the current group version.
2. If a datapoint version is older and its ``allowUpgrade`` value is ``true``, a same-size payload is
   restored directly. A changed-size payload is passed to its model-declared migration callback.
3. If upgrade is not allowed, a datapoint version mismatch reports
   ``SerializationError::DatapointVersion`` (or ``GroupAndDatapointVersion``).
4. An older group version is rejected when upgrades are disallowed. Newer group or datapoint versions
   are always rejected. Migration callbacks must not mutate application state.

API Reference
-------------

.. doxygenstruct:: SerializationStatus
   :members:

See :cpp:enum:`SerializationError` for the error values.

.. doxygenstruct:: Serialization
   :members:

.. doxygenstruct:: Deserialization
   :members:

.. doxygenclass:: DataLayer::Persistence::FileBackend
   :members:

.. doxygenclass:: DataLayer::Persistence::JournalBackend
   :members:
