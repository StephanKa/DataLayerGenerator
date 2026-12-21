#pragma once

#include <array>
#include <cstdint>
#include <helper.h>

namespace DataLayer::Persistence
{
    /// Four-byte marker identifying a legacy persistence file.
    inline constexpr std::array LegacyMagic{ 'D', 'L', 'G', '1' };
    /// Four-byte marker identifying a current persistence record.
    inline constexpr std::array Magic{ 'D', 'L', 'G', '2' };
    /// Legacy persistence layout revision.
    inline constexpr uint16_t LegacyFormatVersion = 1;
    /// Current persistence layout version written to file headers.
    inline constexpr uint16_t FormatVersion = 2;

    /// Original DLG1 file header, retained for reading existing data.
    struct LegacyHeader
    {
        /// Legacy file marker.
        std::array<char, 4> magic{ LegacyMagic };
        /// Legacy layout revision.
        uint16_t formatVersion{ LegacyFormatVersion };
        /// Identifier of the group whose datapoints are stored.
        uint16_t groupId{};
        /// Model version of the group when it was serialized.
        Version groupVersion{};
        /// CRC-32 checksum of the following record bytes.
        uint32_t checksum{};
    };

    /// DLG2 journal record metadata, including integrity protection for its fields.
    struct Header
    {
        /// Current record marker.
        std::array<char, 4> magic{ Magic };
        /// Current layout revision.
        uint16_t formatVersion{ FormatVersion };
        /// Identifier of the stored group.
        uint16_t groupId{};
        /// Model version of the stored group.
        Version groupVersion{};
        /// CRC-32 checksum of the following record bytes.
        uint32_t checksum{};
        /// Number of bytes following this header.
        uint32_t recordsSize{};
        /// Journal sequence; ordinary file backends write zero.
        uint64_t sequence{};
        /// CRC-32 checksum of the defined header fields.
        uint32_t headerChecksum{};
    };

    /// Metadata preceding one serialized datapoint value.
    struct RecordHeader
    {
        /// Identifier of the datapoint represented by this record.
        uint16_t dataPointId{};
        /// Datapoint model version when this record was serialized.
        Version version{};
        /// Number of payload bytes following this record header.
        uint32_t payloadSize{};
    };
}// namespace DataLayer::Persistence
