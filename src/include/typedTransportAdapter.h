#pragma once

#include <cstdint>
#include <detail.h>
#include <trace.h>

namespace DataLayer::Transport
{
    /// Outcome of a typed transport read or write.
    enum class Result : uint8_t
    {
        /// The dispatcher and codec completed successfully.
        ok,
        /// The dispatcher did not provide a readable value of the requested type.
        readRejected,
        /// The request could not be decoded by the application codec.
        invalidPayload,
        /// The dispatcher rejected the decoded write.
        writeRejected,
        /// The application codec could not encode the read value.
        encodeFailed
    };

    /// Shared server-side bridge between an application codec and a dispatcher.
    /// @tparam DispatcherType Dispatcher providing typed getDatapoint and setDatapoint.
    /// @tparam Codec Application codec providing encode(value, response) and decode(request, value).
    /// @tparam Source Trace source identifying the adapter.
    template<typename DispatcherType, typename Codec, Trace::Source Source>
    class TypedAdapter
    {
      public:
        /// Bind caller-owned dispatcher and codec objects.
        /// @param dispatcher Dispatcher enforcing model type and access rules.
        /// @param codec Codec translating protocol values to and from model types.
        constexpr TypedAdapter(DispatcherType &dispatcher, Codec &codec) noexcept : m_dispatcher(dispatcher), m_codec(codec)
        {}

        /// Read a typed datapoint and pass it to the application codec.
        /// @tparam T Exact datapoint value type.
        /// @tparam Response Application-defined response representation.
        /// @param identifier Current or legacy datapoint identifier.
        /// @param response Destination managed by the codec.
        /// @return Read or encoding status.
        /// @note Codec exceptions propagate; the codec may modify response on failure.
        template<typename T, typename Response>
        [[nodiscard]] Result read(uint32_t identifier, Response &response) const
        {
            T value{};
            if (!m_dispatcher.getDatapoint(identifier, value))
            {
                return traceResult(identifier, Result::readRejected);
            }
            return traceResult(identifier, m_codec.encode(value, response) ? Result::ok : Result::encodeFailed);
        }

        /// Decode an application request and apply it through the dispatcher.
        /// @tparam T Exact datapoint value type.
        /// @tparam Request Application-defined request representation.
        /// @param identifier Current or legacy datapoint identifier.
        /// @param request Request passed to the codec.
        /// @return Decoding or dispatcher status.
        /// @note Codec exceptions propagate. A failed decode never dispatches a write.
        template<typename T, typename Request>
        [[nodiscard]] Result write(uint32_t identifier, const Request &request) const
        {
            T value{};
            if (!m_codec.decode(request, value))
            {
                return traceResult(identifier, Result::invalidPayload);
            }
            const auto result = m_dispatcher.setDatapoint(identifier, value);
            return traceResult(identifier, result.success && result.check == Detail::RangeCheck::ok ? Result::ok : Result::writeRejected);
        }

      private:
        [[nodiscard]] static Result traceResult([[maybe_unused]] uint32_t identifier, Result result) noexcept
        {
#ifdef USE_TRACE_HOOKS
            Trace::emit(
              { .kind = Trace::EventKind::Transport, .source = Source, .identifier = identifier, .detail = static_cast<uint32_t>(result), .success = result == Result::ok });
#endif
            return result;
        }

        DispatcherType &m_dispatcher;
        Codec &m_codec;
    };
}// namespace DataLayer::Transport
