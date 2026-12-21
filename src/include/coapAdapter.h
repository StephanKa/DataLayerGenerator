#pragma once

#ifdef USE_COAP_ADAPTER
#include <typedTransportAdapter.h>

namespace DataLayer::Coap
{
    /// CoAP server bridge; the application owns the server, resource mapping, and codec.
    /// @tparam DispatcherType Typed datapoint dispatcher.
    /// @tparam Codec Application-provided CoAP payload codec.
    template<typename DispatcherType, typename Codec>
    class Adapter : public Transport::TypedAdapter<DispatcherType, Codec, Trace::Source::Coap>
    {
        using Base = Transport::TypedAdapter<DispatcherType, Codec, Trace::Source::Coap>;

      public:
        using Base::Base;
    };

    /// Deduce the dispatcher and codec types from their references.
    template<typename DispatcherType, typename Codec>
    Adapter(DispatcherType &, Codec &) -> Adapter<DispatcherType, Codec>;

    /// Common typed transport status.
    using Result = Transport::Result;
}// namespace DataLayer::Coap
#endif
