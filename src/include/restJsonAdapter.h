#pragma once

#ifdef USE_REST_JSON_ADAPTER
#include <typedTransportAdapter.h>

namespace DataLayer::RestJson
{
    /// REST/JSON server bridge; the application owns the server, routes, and JSON codec.
    /// @tparam DispatcherType Typed datapoint dispatcher.
    /// @tparam Codec Application-provided JSON codec.
    template<typename DispatcherType, typename Codec>
    class Adapter : public Transport::TypedAdapter<DispatcherType, Codec, Trace::Source::RestJson>
    {
        using Base = Transport::TypedAdapter<DispatcherType, Codec, Trace::Source::RestJson>;

      public:
        using Base::Base;
    };

    /// Deduce the dispatcher and codec types from their references.
    template<typename DispatcherType, typename Codec>
    Adapter(DispatcherType &, Codec &) -> Adapter<DispatcherType, Codec>;

    /// Common typed transport status.
    using Result = Transport::Result;
}// namespace DataLayer::RestJson
#endif
