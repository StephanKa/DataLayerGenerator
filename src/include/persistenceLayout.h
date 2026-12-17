#pragma once

#include <array>
#include <cstdint>
#include <helper.h>

namespace DataLayer::Persistence
{
    /// Four-byte marker identifying a DataLayer persistence file.
    inline constexpr std::array Magic{ 'D', 'L', 'G', '1' };
    /// Current persistence layout version written to file headers.
    inline constexpr uint16_t FormatVersion = 1;

    /// File-level metadata preceding the persistence records.
    struct Header
    {
        /// File marker; must match @c Magic.
        std::array<char, 4> magic{ Magic };
        /// Layout revision; must match @c FormatVersion.
        uint16_t formatVersion{ FormatVersion };
        /// Identifier of the group whose datapoints are stored.
        uint16_t groupId{};
        /// Model version of the group when it was serialized.
        Version groupVersion{};
        /// CRC-32 checksum of the record bytes following this header.
        uint32_t checksum{};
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
