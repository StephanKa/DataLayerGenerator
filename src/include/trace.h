#pragma once

#include <cstdint>

namespace DataLayer::Trace
{
    /// Category of a trace event emitted by the framework.
    enum class EventKind : uint8_t
    {
        /// A mapped or dispatched datapoint write was rejected.
        WriteRejected,
        /// A datapoint value failed its range check.
        RangeRejected,
        /// A group serialization or deserialization operation failed.
        PersistenceError,
        /// A transport adapter operation was attempted.
        Transport
    };

    /// Framework component associated with a trace event.
    enum class Source : uint8_t
    {
        /// Core datapoint or dispatcher logic.
        Core,
        /// Group persistence logic.
        Persistence,
        /// CAN adapter.
        Can,
        /// MQTT adapter.
        Mqtt,
        /// OPC UA adapter.
        OpcUa,
        /// CoAP adapter.
        Coap,
        /// REST/JSON adapter.
        RestJson
    };

    /// Compact trace event passed to the application hook.
    struct Record
    {
        /// Kind of event.
        EventKind kind;
        /// Component that emitted the event.
        Source source;
        /// Datapoint or group identifier associated with the event, or zero when not applicable.
        uint32_t identifier;
        /// Event-specific detail code, such as a range check, persistence error, or adapter result.
        uint32_t detail;
        /// Whether the reported operation succeeded.
        bool success;
    };

#ifdef USE_TRACE_HOOKS
    /// Default trace hook macro; applications may define it before including DataLayer headers.
#ifndef DATALAYER_TRACE_HOOK
#define DATALAYER_TRACE_HOOK(record) static_cast<void>(record)
#endif

    /// Forward a trace record to the configured application hook.
    /// This function is available when `USE_TRACE_HOOKS` is defined.
    /// @param record Event record to forward.
    inline void emit(const Record &record) noexcept
    {
        DATALAYER_TRACE_HOOK(record);
    }
#endif
}// namespace DataLayer::Trace
