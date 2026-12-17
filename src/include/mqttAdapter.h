#pragma once

#include <cstddef>
#include <cstring>
#include <dispatcher.h>
#include <span>
#include <string_view>
#include <trace.h>
#include <type_traits>

namespace DataLayer::Mqtt
{
    /// Outcome of publishing or applying an MQTT binary payload.
    enum class Result : uint8_t
    {
        /// The operation completed successfully.
        ok,
        /// The client did not accept the outgoing message.
        publishFailed,
        /// The incoming payload size differs from the value size.
        invalidPayload,
        /// The dispatcher rejected the incoming datapoint write.
        rejected
    };

    /// Application-provided MQTT publishing interface.
    class Client
    {
      public:
        /// Virtual destructor for implementations used through a @ref Client reference.
        virtual ~Client() = default;

        /// Publish a binary payload to a topic.
        /// @param topic Destination topic.
        /// @param payload Bytes to publish.
        /// @param retain Whether the MQTT message should be retained.
        /// @return `true` if the client accepts the message; otherwise `false`.
        virtual bool publish(std::string_view topic, std::span<const std::byte> payload, bool retain) noexcept = 0;
    };

    /// Adapts an MQTT client to a datapoint dispatcher using binary value representations.
    /// @tparam DispatcherType Dispatcher type providing `setDatapoint`.
    template<typename DispatcherType>
    class Adapter
    {
      public:
        /// Bind the adapter to an application client and dispatcher.
        /// @param client Client used to publish outgoing messages.
        /// @param dispatcher Dispatcher used to apply incoming values.
        constexpr Adapter(Client &client, DispatcherType &dispatcher) noexcept : m_client(client), m_dispatcher(dispatcher)
        {}

        /// Publish a trivially-copyable value as its in-memory bytes.
        /// @tparam T Value type; it must be trivially copyable.
        /// @param topic Destination topic.
        /// @param value Value whose bytes form the payload.
        /// @param retain Whether the message should be retained; defaults to `false`.
        /// @return `ok` if the client accepts the message, or `publishFailed` otherwise.
        template<typename T>
        [[nodiscard]] Result publish(std::string_view topic, const T &value, bool retain = false) noexcept
        {
            static_assert(std::is_trivially_copyable_v<T>, "MQTT binary transport requires a trivially copyable value");
            const auto payload = std::as_bytes(std::span{ &value, 1 });
            return traceResult(0, m_client.publish(topic, payload, retain) ? Result::ok : Result::publishFailed);
        }

        /// Decode a binary payload as a value and route it through the dispatcher.
        /// @tparam T Value type expected in the payload; it must be trivially copyable.
        /// @param dataPointId Identifier of the datapoint to update.
        /// @param payload Incoming value bytes; its size must equal `sizeof(T)`.
        /// @return `invalidPayload` for a size mismatch, `rejected` if dispatch fails,
        /// or `ok` if the dispatcher reports success.
        /// @note The adapter does not inspect the dispatcher's range-check result.
        template<typename T>
        [[nodiscard]] Result applySet(uint32_t dataPointId, std::span<const std::byte> payload) const noexcept
        {
            static_assert(std::is_trivially_copyable_v<T>, "MQTT binary transport requires a trivially copyable value");
            if (payload.size() != sizeof(T))
            {
                return traceResult(dataPointId, Result::invalidPayload);
            }

            T value{};
            std::memcpy(&value, payload.data(), sizeof(T));
            return traceResult(dataPointId, m_dispatcher.setDatapoint(dataPointId, value).success ? Result::ok : Result::rejected);
        }

      private:
        static Result traceResult(uint32_t identifier, Result result) noexcept
        {
#ifdef USE_TRACE_HOOKS
            Trace::emit({ .kind = Trace::EventKind::Transport,
              .source = Trace::Source::Mqtt,
              .identifier = identifier,
              .detail = static_cast<uint32_t>(result),
              .success = result == Result::ok });
#endif
            return result;
        }

        Client &m_client;
        DispatcherType &m_dispatcher;
    };
}// namespace DataLayer::Mqtt
