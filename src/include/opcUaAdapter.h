#pragma once

#ifdef USE_OPCUA_ADAPTER
#include <typedTransportAdapter.h>

namespace DataLayer::OpcUa
{
    /// OPC UA server bridge; the application owns the server, node mapping, and codec.
    /// @tparam DispatcherType Typed datapoint dispatcher.
    /// @tparam Codec Application-provided OPC UA value codec.
    template<typename DispatcherType, typename Codec>
    class Adapter : public Transport::TypedAdapter<DispatcherType, Codec, Trace::Source::OpcUa>
    {
        using Base = Transport::TypedAdapter<DispatcherType, Codec, Trace::Source::OpcUa>;

      public:
        using Base::Base;
    };

    /// Deduce the dispatcher and codec types from their references.
    template<typename DispatcherType, typename Codec>
    Adapter(DispatcherType &, Codec &) -> Adapter<DispatcherType, Codec>;

    /// Common typed transport status.
    using Result = Transport::Result;
}// namespace DataLayer::OpcUa
#endif
