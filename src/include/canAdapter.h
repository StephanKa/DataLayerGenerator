#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <dispatcher.h>
#include <span>
#include <trace.h>
#include <type_traits>

namespace DataLayer::Can
{
    /// Payload size of a classic CAN frame.
    inline constexpr size_t StandardPayloadSize = 8;
    /// Maximum payload storage supported for CAN FD frames.
    inline constexpr size_t MaximumPayloadSize = 64;

    /// Outcome of publishing or applying a CAN frame.
    enum class Result : uint8_t
    {
        /// The operation completed successfully.
        ok,
        /// The bus did not accept the outgoing frame.
        sendFailed,
        /// The value exceeds the adapter's configured payload capacity.
        payloadTooLarge,
        /// The incoming frame length does not match the value or exceeds capacity.
        invalidPayload,
        /// The dispatcher rejected the incoming datapoint write.
        rejected
    };

    /// CAN frame representation used by the adapter.
    struct Frame
    {
        /// Datapoint identifier carried by this frame.
        uint32_t identifier{};
        /// Number of valid bytes in @ref payload.
        uint8_t length{};
        /// Payload storage, sized for the maximum supported CAN FD payload.
        std::array<std::byte, MaximumPayloadSize> payload{};
    };

    /// Application-provided CAN transport.
    class Bus
    {
      public:
        /// Virtual destructor for implementations used through a @ref Bus reference.
        virtual ~Bus() = default;

        /// Send one frame through the application-selected CAN driver.
        /// @param frame Frame to send.
        /// @return `true` if the bus accepted the frame; otherwise `false`.
        virtual bool send(const Frame &frame) noexcept = 0;
    };

    /// Adapts a CAN bus to a datapoint dispatcher using binary value representations.
    /// @tparam DispatcherType Dispatcher type providing `setDatapoint`.
    /// @tparam PayloadCapacity Maximum value size accepted by this adapter; defaults to classic CAN capacity.
    template<typename DispatcherType, size_t PayloadCapacity = StandardPayloadSize>
    class Adapter
    {
        static_assert(PayloadCapacity > 0 && PayloadCapacity <= MaximumPayloadSize);

      public:
        /// Bind the adapter to an application bus and dispatcher.
        /// @param bus Bus used to send outgoing frames.
        /// @param dispatcher Dispatcher used to apply incoming values.
        constexpr Adapter(Bus &bus, DispatcherType &dispatcher) noexcept : m_bus(bus), m_dispatcher(dispatcher)
        {}

        /// Publish a trivially-copyable value as the frame's in-memory bytes.
        /// @tparam T Value type; it must be trivially copyable.
        /// @param identifier Identifier assigned to the outgoing frame.
        /// @param value Value whose bytes form the frame payload.
        /// @return `ok` if sent, `payloadTooLarge` if it exceeds `PayloadCapacity`, or `sendFailed` if the bus rejects it.
        template<typename T>
        [[nodiscard]] Result publish(uint32_t identifier, const T &value) noexcept
        {
            static_assert(std::is_trivially_copyable_v<T>, "CAN transport requires a trivially copyable value");
            if constexpr (sizeof(T) > PayloadCapacity)
            {
                return traceResult(identifier, Result::payloadTooLarge);
            }

            Frame frame{ .identifier = identifier, .length = static_cast<uint8_t>(sizeof(T)) };
            std::memcpy(frame.payload.data(), &value, sizeof(T));
            return traceResult(identifier, m_bus.send(frame) ? Result::ok : Result::sendFailed);
        }

        /// Decode a frame as a trivially-copyable value and route it through the dispatcher.
        /// @tparam T Value type expected in the frame; it must be trivially copyable.
        /// @param frame Incoming frame containing the datapoint identifier and value bytes.
        /// @return `invalidPayload` for an unexpected length, `rejected` if dispatch fails,
        /// or `ok` if the dispatcher reports success.
        /// @note The adapter does not inspect the dispatcher's range-check result.
        template<typename T>
        [[nodiscard]] Result applySet(const Frame &frame) const noexcept
        {
            static_assert(std::is_trivially_copyable_v<T>, "CAN transport requires a trivially copyable value");
            if (frame.length != sizeof(T) || frame.length > PayloadCapacity)
            {
                return traceResult(frame.identifier, Result::invalidPayload);
            }

            T value{};
            std::memcpy(&value, frame.payload.data(), sizeof(T));
            return traceResult(frame.identifier, m_dispatcher.setDatapoint(frame.identifier, value).success ? Result::ok : Result::rejected);
        }

      private:
        static Result traceResult(uint32_t identifier, Result result) noexcept
        {
#ifdef USE_TRACE_HOOKS
            Trace::emit({ .kind = Trace::EventKind::Transport,
              .source = Trace::Source::Can,
              .identifier = identifier,
              .detail = static_cast<uint32_t>(result),
              .success = result == Result::ok });
#endif
            return result;
        }

        Bus &m_bus;
        DispatcherType &m_dispatcher;
    };
}// namespace DataLayer::Can
