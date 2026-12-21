#pragma once

#ifdef USE_FILE_PERSISTENCE
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <serialization.h>
#include <span>
#include <vector>

namespace DataLayer::Persistence
{
    /// Operations required from an application-owned rotating-slot device.
    /// Slot offsets and lengths are in bytes. Erase must restore bytes to 0xff.
    /// Flush must make preceding operations durable and ordered. Programming the
    /// four-byte commit marker at offset zero must be atomic, independently of
    /// other bytes. Calls must not race with other accesses to the same slots.
    template<typename Device>
    concept JournalDevice = requires(Device &device, const Device &reader, size_t slot, size_t offset, std::span<std::byte> input, std::span<const std::byte> output) {
        { reader.read(slot, offset, input) } -> std::convertible_to<bool>;
        { device.erase(slot) } -> std::convertible_to<bool>;
        { device.program(slot, offset, output) } -> std::convertible_to<bool>;
        { device.flush() } -> std::convertible_to<bool>;
    };

    /// Metadata stored immediately after each slot's atomic commit marker.
    struct JournalSlotHeader
    {
        /// Slot envelope marker.
        std::array<char, 4> magic{ 'D', 'L', 'J', '1' };
        /// Slot envelope revision.
        uint16_t formatVersion{ 1 };
        /// Monotonically increasing journal sequence.
        uint64_t sequence{};
        /// Number of bytes in the enclosed persistence record.
        uint32_t payloadSize{};
        /// CRC-32 of the enclosed record.
        uint32_t payloadChecksum{};
        /// CRC-32 of the defined envelope fields.
        uint32_t headerChecksum{};
    };

    /// Calculate a journal envelope checksum without depending on structure padding.
    /// @param header Slot metadata to protect.
    /// @return CRC-32 of its defined fields.
    [[nodiscard]] inline uint32_t journalHeaderCrc(const JournalSlotHeader &header)
    {
        std::vector<std::byte> bytes;
        append(bytes, header.magic);
        append(bytes, header.formatVersion);
        append(bytes, header.sequence);
        append(bytes, header.payloadSize);
        append(bytes, header.payloadChecksum);
        return crc32(bytes);
    }

    /// Storage backend that rotates complete DLG2 records over independent slots.
    /// @tparam Device Application device satisfying JournalDevice.
    /// @tparam SlotCount Number of independent erase units, at least two.
    /// @tparam SlotBytes Capacity of each independent erase unit in bytes.
    template<JournalDevice Device, size_t SlotCount, size_t SlotBytes>
    class JournalBackend
    {
        static_assert(SlotCount >= 2);
        static_assert(SlotBytes >= sizeof(uint32_t) + sizeof(JournalSlotHeader) + sizeof(Header));

        static constexpr uint32_t Committed = 0x434C4744U;
        static constexpr size_t HeaderOffset = sizeof(uint32_t);
        static constexpr size_t PayloadOffset = HeaderOffset + sizeof(JournalSlotHeader);

        enum class PayloadState
        {
            Valid,
            Corrupt,
            Unsupported
        };

        struct ScanResult
        {
            bool found{};
            bool committed{};
            bool unsupported{};
            size_t slot{};
            uint64_t sequence{};
            std::vector<std::byte> bytes{};
        };

      public:
        /// Bind a caller-owned device whose lifetime exceeds this backend.
        /// @param device Storage implementing the documented slot contract.
        explicit JournalBackend(Device &device) : m_device(device)
        {}

        /// Write and commit a DLG2 record to the next slot.
        /// @param input Complete DLG2 record produced by serialization.
        /// @return True only after verification, atomic commit, and flush succeed.
        [[nodiscard]] bool write(std::span<const std::byte> input)
        {
            m_error = SerializationError::None;
            if (input.size() > SlotBytes - PayloadOffset || input.size() > MaxPersistenceFileSize || classify(input) != PayloadState::Valid)
            {
                m_error = SerializationError::InvalidFormat;
                return false;
            }
            ScanResult current{};
            if (!scan(current))
            {
                return false;
            }
            if ((current.committed && !current.found) || current.unsupported || current.sequence == std::numeric_limits<uint64_t>::max())
            {
                m_error = current.unsupported ? SerializationError::UnsupportedVersion : SerializationError::InvalidFormat;
                return false;
            }

            const auto nextSlot = current.found ? (current.slot + 1U) % SlotCount : 0U;
            const auto sequence = current.found ? current.sequence + 1U : 1U;
            std::vector<std::byte> payload(input.begin(), input.end());
            Header record{};
            size_t offset = 0;
            if (!DataLayer::Persistence::read(std::span{ payload }, offset, record) || record.magic != Magic || record.formatVersion != FormatVersion)
            {
                m_error = SerializationError::InvalidFormat;
                return false;
            }
            record.sequence = sequence;
            record.headerChecksum = headerCrc(record);
            std::memcpy(payload.data(), &record, sizeof(record));

            JournalSlotHeader header{ .sequence = sequence, .payloadSize = static_cast<uint32_t>(payload.size()), .payloadChecksum = crc32(payload) };
            header.headerChecksum = journalHeaderCrc(header);
            if (!m_device.erase(nextSlot) || !m_device.flush() || !m_device.program(nextSlot, HeaderOffset, std::as_bytes(std::span{ &header, 1 }))
                || !m_device.program(nextSlot, PayloadOffset, payload) || !m_device.flush())
            {
                m_error = SerializationError::StorageFailure;
                return false;
            }

            JournalSlotHeader verifiedHeader{};
            std::vector<std::byte> verifiedPayload(payload.size());
            if (!m_device.read(nextSlot, HeaderOffset, std::as_writable_bytes(std::span{ &verifiedHeader, 1 })) || !m_device.read(nextSlot, PayloadOffset, verifiedPayload))
            {
                m_error = SerializationError::StorageFailure;
                return false;
            }
            if (verifiedHeader.magic != header.magic || verifiedHeader.formatVersion != header.formatVersion || verifiedHeader.sequence != sequence
                || verifiedHeader.payloadSize != payload.size() || verifiedHeader.payloadChecksum != header.payloadChecksum
                || verifiedHeader.headerChecksum != header.headerChecksum || verifiedHeader.headerChecksum != journalHeaderCrc(verifiedHeader)
                || verifiedHeader.payloadChecksum != crc32(verifiedPayload) || verifiedPayload != payload)
            {
                m_error = SerializationError::ChecksumMismatch;
                return false;
            }
            const uint32_t marker = Committed;
            if (!m_device.program(nextSlot, 0, std::as_bytes(std::span{ &marker, 1 })) || !m_device.flush())
            {
                m_error = SerializationError::StorageFailure;
                return false;
            }
            uint32_t verifiedMarker{};
            if (!m_device.read(nextSlot, 0, std::as_writable_bytes(std::span{ &verifiedMarker, 1 })))
            {
                m_error = SerializationError::StorageFailure;
                return false;
            }
            if (verifiedMarker != Committed)
            {
                m_error = SerializationError::InvalidFormat;
                return false;
            }
            return true;
        }

        /// Return the size of the newest intact committed record.
        /// @return Record size, or nullopt when recovery is impossible.
        [[nodiscard]] std::optional<size_t> size() const
        {
            m_error = SerializationError::None;
            ScanResult result{};
            if (!scan(result) || !result.found || result.unsupported)
            {
                if (m_error == SerializationError::None)
                {
                    m_error = result.unsupported ? SerializationError::UnsupportedVersion : SerializationError::InvalidFormat;
                }
                return std::nullopt;
            }
            return result.bytes.size();
        }

        /// Read the newest intact committed record into an exactly sized buffer.
        /// @param output Destination buffer.
        /// @return True if recovery and copying succeed.
        [[nodiscard]] bool read(std::span<std::byte> output) const
        {
            m_error = SerializationError::None;
            ScanResult result{};
            if (!scan(result) || !result.found || result.unsupported || output.size() != result.bytes.size())
            {
                if (m_error == SerializationError::None)
                {
                    m_error = result.unsupported ? SerializationError::UnsupportedVersion : SerializationError::InvalidFormat;
                }
                return false;
            }
            std::ranges::copy(result.bytes, output.begin());
            return true;
        }

        /// Return the most recent operation's failure code.
        /// @return None after success, otherwise a persistence error.
        [[nodiscard]] SerializationError error() const noexcept
        {
            return m_error;
        }

      private:
        [[nodiscard]] static PayloadState classify(std::span<const std::byte> bytes)
        {
            Header header{};
            size_t offset = 0;
            if (!DataLayer::Persistence::read(bytes, offset, header))
            {
                return PayloadState::Corrupt;
            }
            if (header.magic != Magic)
            {
                return header.magic[0] == 'D' && header.magic[1] == 'L' && header.magic[2] == 'G' ? PayloadState::Unsupported : PayloadState::Corrupt;
            }
            if (header.headerChecksum != headerCrc(header))
            {
                return PayloadState::Corrupt;
            }
            if (header.formatVersion != FormatVersion)
            {
                return PayloadState::Unsupported;
            }
            if (header.recordsSize != bytes.size() - offset || header.checksum != crc32(bytes.subspan(offset)))
            {
                return PayloadState::Corrupt;
            }
            while (offset < bytes.size())
            {
                RecordHeader record{};
                if (!DataLayer::Persistence::read(bytes, offset, record) || record.payloadSize > bytes.size() - offset)
                {
                    return PayloadState::Corrupt;
                }
                offset += record.payloadSize;
            }
            return PayloadState::Valid;
        }

        [[nodiscard]] bool scan(ScanResult &result) const
        {
            for (size_t slot = 0; slot < SlotCount; ++slot)
            {
                uint32_t marker{};
                if (!m_device.read(slot, 0, std::as_writable_bytes(std::span{ &marker, 1 })))
                {
                    m_error = SerializationError::StorageFailure;
                    return false;
                }
                if (marker != Committed)
                {
                    continue;
                }
                result.committed = true;
                JournalSlotHeader header{};
                if (!m_device.read(slot, HeaderOffset, std::as_writable_bytes(std::span{ &header, 1 })))
                {
                    m_error = SerializationError::StorageFailure;
                    return false;
                }
                if (header.magic != JournalSlotHeader{}.magic || header.headerChecksum != journalHeaderCrc(header) || header.payloadSize > SlotBytes - PayloadOffset
                    || header.payloadSize > MaxPersistenceFileSize)
                {
                    continue;
                }
                if (result.found && header.sequence == result.sequence)
                {
                    m_error = SerializationError::InvalidFormat;
                    return false;
                }
                if (result.found && header.sequence < result.sequence)
                {
                    continue;
                }
                if (header.formatVersion != 1)
                {
                    result.found = true;
                    result.unsupported = true;
                    result.slot = slot;
                    result.sequence = header.sequence;
                    continue;
                }
                std::vector<std::byte> payload(header.payloadSize);
                if (!m_device.read(slot, PayloadOffset, payload))
                {
                    m_error = SerializationError::StorageFailure;
                    return false;
                }
                if (header.payloadChecksum != crc32(payload))
                {
                    continue;
                }
                const auto state = classify(payload);
                if (state == PayloadState::Corrupt)
                {
                    continue;
                }
                if (state == PayloadState::Valid)
                {
                    Header record{};
                    size_t offset = 0;
                    if (!DataLayer::Persistence::read(std::span{ payload }, offset, record) || record.sequence != header.sequence)
                    {
                        continue;
                    }
                }
                result.found = true;
                result.unsupported = state == PayloadState::Unsupported;
                result.slot = slot;
                result.sequence = header.sequence;
                result.bytes = std::move(payload);
            }
            return true;
        }

        Device &m_device;
        mutable SerializationError m_error{ SerializationError::None };
    };
}// namespace DataLayer::Persistence
#endif
