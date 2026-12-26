#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <journalBackend.h>
#include <span>
#include <tuple>
#include <vector>

namespace
{
    constexpr size_t SlotCount{ 2 };
    constexpr size_t SlotBytes{ 1024 };
    constexpr uint32_t Committed{ 0x434C4744U };

    struct FuzzDevice
    {
        std::array<std::array<std::byte, SlotBytes>, SlotCount> slots{};

        FuzzDevice()
        {
            for (auto &slot : slots)
            {
                slot.fill(std::byte{ 0xFF });
            }
        }

        bool read(size_t slot, size_t offset, std::span<std::byte> output) const
        {
            if (slot >= slots.size() || offset > SlotBytes || output.size() > SlotBytes - offset)
            {
                return false;
            }
            std::ranges::copy(slots[slot].begin() + static_cast<std::ptrdiff_t>(offset), slots[slot].begin() + static_cast<std::ptrdiff_t>(offset + output.size()), output.begin());
            return true;
        }

        bool erase(size_t slot)
        {
            if (slot >= slots.size())
            {
                return false;
            }
            slots[slot].fill(std::byte{ 0xFF });
            return true;
        }

        bool program(size_t slot, size_t offset, std::span<const std::byte> input)
        {
            if (slot >= slots.size() || offset > SlotBytes || input.size() > SlotBytes - offset)
            {
                return false;
            }
            std::ranges::copy(input, slots[slot].begin() + static_cast<std::ptrdiff_t>(offset));
            return true;
        }

        bool flush()
        {
            return true;
        }
    };

    using Backend = DataLayer::Persistence::JournalBackend<FuzzDevice, SlotCount, SlotBytes>;

    void inspectArbitrarySlots(std::span<const std::byte> input)
    {
        FuzzDevice device;
        std::memcpy(device.slots[0].data(), &Committed, sizeof(Committed));
        const auto copiedSize = std::min(input.size(), SlotBytes - sizeof(Committed));
        std::ranges::copy(input.first(copiedSize), device.slots[0].begin() + sizeof(Committed));

        Backend backend{ device };
        const auto recordSize = backend.size();
        if (recordSize.has_value())
        {
            std::vector<std::byte> recovered(*recordSize);
            std::ignore = backend.read(recovered);
        }
    }

    void inspectRecord(std::span<const std::byte> payload)
    {
        FuzzDevice device;
        Backend backend{ device };
        const auto recordsSize = sizeof(DataLayer::Persistence::RecordHeader) + payload.size();
        std::vector<std::byte> record(sizeof(DataLayer::Persistence::Header) + recordsSize);

        DataLayer::Persistence::RecordHeader recordHeader{
            .dataPointId = 1,
            .payloadSize = static_cast<uint32_t>(payload.size()),
        };
        std::memcpy(record.data() + sizeof(DataLayer::Persistence::Header), &recordHeader, sizeof(recordHeader));
        std::ranges::copy(payload, record.begin() + static_cast<std::ptrdiff_t>(sizeof(DataLayer::Persistence::Header) + sizeof(recordHeader)));

        DataLayer::Persistence::Header header{};
        header.groupId = 1;
        header.recordsSize = static_cast<uint32_t>(recordsSize);
        header.checksum = DataLayer::Persistence::crc32(std::span{ record }.subspan(sizeof(header)));
        header.headerChecksum = DataLayer::Persistence::headerCrc(header);
        std::memcpy(record.data(), &header, sizeof(header));

        if (backend.write(record))
        {
            const auto recordSize = backend.size();
            if (recordSize.has_value())
            {
                std::vector<std::byte> recovered(*recordSize);
                std::ignore = backend.read(recovered);
                std::ignore = backend.write(recovered);
            }
        }

        FuzzDevice arbitraryDevice;
        Backend arbitraryBackend{ arbitraryDevice };
        std::ignore = arbitraryBackend.write(payload);
    }
}// namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const auto input = std::span{ reinterpret_cast<const std::byte *>(data), size };
    inspectArbitrarySlots(input);

    constexpr auto MaxPayload =
      SlotBytes - sizeof(uint32_t) - sizeof(DataLayer::Persistence::JournalSlotHeader) - sizeof(DataLayer::Persistence::Header) - sizeof(DataLayer::Persistence::RecordHeader);
    inspectRecord(input.first(std::min(input.size(), MaxPayload)));
    return 0;
}
