Transport Adapters
==================

The framework provides dependency-free MQTT and CAN adapter headers. They convert trivially-copyable
C++ values to binary payloads and route inbound values through ``Dispatcher::setDatapoint``. This
preserves generated access control and range validation without selecting a networking stack or CAN
driver for the application.

Both adapters use the in-memory representation of the value. Peers must therefore agree on byte order,
floating-point representation, struct layout, and model versions. For interoperable protocols, define
an application-level payload encoding before sending values to another architecture.

OPC UA, CoAP, and REST/JSON
---------------------------

The optional server-side bridges expose typed dispatcher reads and writes to application-provided
protocol implementations. Enable ``ENABLE_OPCUA_ADAPTER``, ``ENABLE_COAP_ADAPTER``, or
``ENABLE_REST_JSON_ADAPTER`` in CMake, or the corresponding ``with_opcua_adapter``,
``with_coap_adapter``, or ``with_rest_json_adapter`` Conan option. All three default to off.
For header-only integration without these build systems, define the corresponding
``USE_OPCUA_ADAPTER``, ``USE_COAP_ADAPTER``, or ``USE_REST_JSON_ADAPTER`` macro consistently.

Include ``opcUaAdapter.h``, ``coapAdapter.h``, or ``restJsonAdapter.h`` and construct
``DataLayer::OpcUa::Adapter``, ``DataLayer::Coap::Adapter``, or
``DataLayer::RestJson::Adapter`` with a dispatcher and an application-owned codec. Both objects
must outlive the adapter. The codec supplies ``bool encode(const T&, Response&)`` and
``bool decode(const Request&, T&)`` for each value and payload type used by the application.
For example, with an application-defined JSON codec and payload types:

.. code-block:: cpp

   DataLayer::RestJson::Adapter adapter{ Dispatcher, jsonCodec };
   auto readStatus = adapter.read<Temperature>(temperature.getId(), jsonResponse);
   auto writeStatus = adapter.write<Temperature>(temperature.getId(), jsonRequest);

The caller selects the exact model type and maps protocol identifiers to current or legacy
datapoint IDs. Reads reject unknown, unreadable, or type-mismatched datapoints; writes decode first,
then use the dispatcher to enforce type, access, and range checks. The shared
``DataLayer::Transport::Result`` reports ``ok``, ``readRejected``, ``invalidPayload``,
``writeRejected``, or ``encodeFailed``. A failed decode does not write; a failed encode may have
modified the response. Codec exceptions propagate to the caller.

Applications own the protocol stack, network routing, authentication, transport security,
protocol-status translation, and payload codecs (including JSON). These bridges do not implement
protocol servers or claim interoperability with any particular stack.

Trace Hooks
-----------

Set ``-DENABLE_TRACE_HOOKS=ON`` and define ``DATALAYER_TRACE_HOOK(record)`` before including any
DataLayer header to receive lightweight, application-owned instrumentation. The macro receives a
``DataLayer::Trace::Record`` with an event kind, source, identifier, detail code, and success flag.
No trace calls are compiled when the option is disabled.

.. code-block:: cpp

   void recordTrace(const DataLayer::Trace::Record& record) noexcept;
   #define DATALAYER_TRACE_HOOK(record) recordTrace(record)
   #include <datalayer.h>

Rejected mapping/dispatcher writes emit ``WriteRejected``; direct range failures emit
``RangeRejected``; failed group serialization/deserialization emits ``PersistenceError``; and each
CAN or MQTT publish/apply operation and each OPC UA, CoAP, or REST/JSON bridge operation emits
``Transport``. ``detail`` contains the corresponding ``RangeCheck``, ``SerializationError``,
CAN or MQTT ``Result``, or ``DataLayer::Transport::Result`` enum value.

Change Notifications
--------------------

Every datapoint supports up to four allocation-free observers. They are invoked after a successful
write, including writes that enter through a group mapping or dispatcher. ``setChangeCallback`` keeps
its original single-callback behavior by replacing every registered observer.

.. code-block:: cpp

   void onTemperature(const Temperature& value, void* context) noexcept;

   temperature.setChangeCallback(onTemperature, applicationContext);
   temperature.addChangeCallback(publishTemperature, telemetryContext);
   std::ignore = temperature.set(Temperature{ .raw = 2310, .value = 23.1f });
   temperature.removeChangeCallback(publishTemperature, telemetryContext);
   temperature.clearChangeCallbacks();

``addChangeCallback`` returns ``false`` for a null callback or when all four slots are occupied;
registering the same callback/context pair more than once is idempotent. The caller owns callback
lifetime, synchronization, and ISR/thread-safety decisions. Observers are not invoked when a range
check rejects the value.

Each generated group info also supports four allocation-free observers. A group observer receives
the global datapoint ID, allowing one callback to react to every change in that group without knowing
the datapoint value type:

.. code-block:: cpp

   void onConfigurationChanged(uint32_t datapointId, void* context) noexcept;

   ConfigurationInfo.addChangeCallback(onConfigurationChanged, applicationContext);
   std::ignore = temperature.set(Temperature{ .raw = 2310, .value = 23.1f });
   ConfigurationInfo.removeChangeCallback(onConfigurationChanged, applicationContext);
   ConfigurationInfo.clearChangeCallbacks();

Datapoint and group observers run after successful whole-value writes, indexed array writes, and
deserialization. Both registries use fixed storage and perform no allocation. Callback execution is
synchronous; callers remain responsible for synchronization and callback lifetime.

MQTT
----

Include ``mqttAdapter.h`` and implement ``DataLayer::Mqtt::Client`` using the MQTT client library
chosen by the application. The framework does not connect, subscribe, or manage reconnects.

.. code-block:: cpp

   class ApplicationMqttClient final : public DataLayer::Mqtt::Client
   {
   public:
       bool publish(std::string_view topic, std::span<const std::byte> payload, bool retain) noexcept override;
   };

   ApplicationMqttClient client;
   DataLayer::Mqtt::Adapter mqtt{ client, Dispatcher };

   mqtt.publish("plant/temperature", temperature());
   mqtt.applySet<Temperature>(temperature.getId(), incomingPayload);

``publish`` returns ``DataLayer::Mqtt::Result::publishFailed`` when the client rejects the message.
``applySet`` rejects payloads with the wrong byte size and reports writes that fail dispatcher access,
type, or range validation as ``rejected``.

CAN and CAN FD
--------------

Include ``canAdapter.h`` and implement ``DataLayer::Can::Bus`` for the target CAN driver. A
``DataLayer::Can::Frame`` contains an identifier, byte length, and a payload with capacity for a CAN FD
frame.

.. code-block:: cpp

   class ApplicationCanBus final : public DataLayer::Can::Bus
   {
   public:
       bool send(const DataLayer::Can::Frame& frame) noexcept override;
   };

   ApplicationCanBus bus;
   DataLayer::Can::Adapter can{ bus, Dispatcher };       // standard CAN: 8-byte payload limit
   DataLayer::Can::Adapter<decltype(Dispatcher), 64> canFd{ bus, Dispatcher };

   can.publish(temperature.getId(), temperature());
   can.applySet<Temperature>(receivedFrame);

The frame identifier is passed directly to the dispatcher as the datapoint ID. Applications should
reserve and filter identifiers consistently with the model's group base IDs. ``publish`` returns
``payloadTooLarge`` when the typed value does not fit the selected capacity. Use the default adapter
for classic CAN and a capacity of ``64`` for CAN FD.
