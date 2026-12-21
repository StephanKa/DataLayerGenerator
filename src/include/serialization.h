#pragma once

#include <array>
#include <concepts>
#include <cstring>
#include <detail.h>
#include <filesystem>
#include <fstream>
#include <helper.h>
#include <limits>
#include <optional>
#include <persistenceLayout.h>
#include <tuple>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#define DATALAYER_UNDEFINE_NOMINMAX
#endif
#include <Windows.h>
#ifdef DATALAYER_UNDEFINE_NOMINMAX
#undef NOMINMAX
#undef DATALAYER_UNDEFINE_NOMINMAX
#endif
#endif

/// Maximum accepted size, in bytes, of a persistence file during deserialization.
inline constexpr size_t MaxPersistenceFileSize = 16 * 1024 * 1024;

/// Reason a persistence operation failed or encountered an upgrade condition.
enum class SerializationError : uint8_t
{
    /// No serialization error was reported.
    None,
    /// The stored group version is older and group upgrades are disallowed.
    GroupVersion,
    /// A datapoint version is incompatible or its migration could not be applied.
    DatapointVersion,
    /// Both a group-version and datapoint-version issue were encountered.
    GroupAndDatapointVersion,
    /// The file, record, or backend operation is invalid or incomplete.
    InvalidFormat,
    /// The checksum of the stored records differs from the header checksum.
    ChecksumMismatch,
    /// The file belongs to a different group identifier.
    GroupIdMismatch,
    /// A storage device reported an I/O failure.
    StorageFailure,
    /// The newest committed journal uses an unsupported format.
    UnsupportedVersion
};

/// Result and diagnostic information returned by a persistence operation.
struct SerializationStatus
{
    /// Whether the operation succeeded.
    bool result{ false };
    /// Number of bytes reported as written, read, or processed by the operation.
    size_t size{ 0 };
    /// Error or version condition reported by the operation.
    SerializationError errorCode{ SerializationError::None };
};

namespace DataLayer::Persistence
{
    /// Calculate the CRC-32 checksum used for persisted record bytes.
    /// @param data Bytes over which to calculate the checksum.
    /// @return CRC-32 checksum of `data`.
    [[nodiscard]] inline uint32_t crc32(std::span<const std::byte> data) noexcept
    {
        uint32_t checksum = 0xFFFFFFFFU;
        for (const auto byte : data)
        {
            checksum ^= std::to_integer<uint8_t>(byte);
            for (uint8_t bit = 0; bit < 8; ++bit)
            {
                checksum = (checksum >> 1U) ^ (0xEDB88320U & (0U - (checksum & 1U)));
            }
        }
        return ~checksum;
    }

    /// Append the object representation of a value to a byte buffer.
    /// @tparam Value Type of the value.
    /// @param output Buffer to extend.
    /// @param value Value whose bytes are appended.
    /// @note This is a persistence implementation helper.
    template<typename Value>
    void append(std::vector<std::byte> &output, const Value &value)
    {
        const auto bytes = std::as_bytes(std::span{ &value, 1 });
        output.insert(output.end(), bytes.begin(), bytes.end());
    }

    /// Calculate a DLG2 header checksum without depending on structure padding.
    /// @param header Header whose defined fields are protected.
    /// @return CRC-32 of the header fields excluding the checksum itself.
    [[nodiscard]] inline uint32_t headerCrc(const Header &header)
    {
        std::vector<std::byte> bytes;
        append(bytes, header.magic);
        append(bytes, header.formatVersion);
        append(bytes, header.groupId);
        append(bytes, header.groupVersion.major);
        append(bytes, header.groupVersion.minor);
        append(bytes, header.groupVersion.build);
        append(bytes, header.checksum);
        append(bytes, header.recordsSize);
        append(bytes, header.sequence);
        return crc32(bytes);
    }

    /// Read an object representation from a byte buffer.
    /// @tparam Value Type of the destination value.
    /// @param input Bytes to read.
    /// @param offset Starting offset, advanced on success.
    /// @param value Destination for the bytes.
    /// @return `true` if enough bytes were available; otherwise `false`.
    /// @note This is a persistence implementation helper.
    template<typename Value>
    [[nodiscard]] bool read(std::span<const std::byte> input, size_t &offset, Value &value) noexcept
    {
        if (offset > input.size() || input.size() - offset < sizeof(Value))
        {
            return false;
        }
        std::memcpy(&value, input.data() + offset, sizeof(Value));
        offset += sizeof(Value);
        return true;
    }

    /// Concept required of a persistence backend.
    /// A backend must write byte spans, report an optional stored size, and read into a mutable byte span.
    /// @tparam Backend Backend type being checked.
    template<typename Backend>
    concept StorageBackend = requires(Backend &backend, const Backend &readBackend, std::span<const std::byte> output, std::span<std::byte> input) {
        { backend.write(output) } -> std::convertible_to<bool>;
        { readBackend.size() } -> std::same_as<std::optional<size_t>>;
        { readBackend.read(input) } -> std::convertible_to<bool>;
    };

    /// Obtain a backend-specific failure when available.
    /// @param backend Backend that reported a failure.
    /// @return Its non-success error, or InvalidFormat for ordinary backends.
    template<typename Backend>
    [[nodiscard]] SerializationError backendError(const Backend &backend)
    {
        if constexpr (requires {
                          { backend.error() } -> std::same_as<SerializationError>;
                      })
        {
            const auto error = backend.error();
            return error == SerializationError::None ? SerializationError::InvalidFormat : error;
        }
        else
        {
            return SerializationError::InvalidFormat;
        }
    }

    /// Filesystem-backed implementation of the persistence storage interface.
    class FileBackend
    {
      public:
        /// Construct a backend for the specified file path.
        /// @param path Path used for persistence reads and writes.
        explicit FileBackend(std::filesystem::path path) : m_path(std::move(path))
        {}

        /// Write bytes to the file, using a temporary file before replacing the destination.
        /// @param output Bytes to store.
        /// @return `true` if the write and replacement succeed; otherwise `false`.
        [[nodiscard]] bool write(const std::span<const std::byte> output)
        {
            auto temporaryPath = m_path;
            temporaryPath += ".tmp";
            {
                std::ofstream outputFile(temporaryPath, std::ios::binary | std::ios::trunc);
                outputFile.write(reinterpret_cast<const char *>(output.data()), static_cast<std::streamsize>(output.size()));
                outputFile.close();
                if (outputFile.fail())
                {
                    return false;
                }
            }

            std::error_code error;
            std::filesystem::rename(temporaryPath, m_path, error);
            if (error)
            {
#ifdef _WIN32
                return MoveFileExW(temporaryPath.c_str(), m_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
                return false;
#endif
            }
            return !error;
        }

        /// Query the file size.
        /// @return File size in bytes, or `std::nullopt` if the size cannot be obtained.
        [[nodiscard]] std::optional<size_t> size() const
        {
            std::error_code error;
            const auto result = std::filesystem::file_size(m_path, error);
            if (error || result > std::numeric_limits<size_t>::max())
            {
                return std::nullopt;
            }
            return static_cast<size_t>(result);
        }

        /// Read the requested number of bytes from the file.
        /// @param input Buffer to fill from the beginning of the file.
        /// @return `true` if the read completes without a stream failure; otherwise `false`.
        [[nodiscard]] bool read(const std::span<std::byte> input) const
        {
            std::ifstream inputFile(m_path, std::ios::binary);
            inputFile.read(reinterpret_cast<char *>(input.data()), static_cast<std::streamsize>(input.size()));
            return !inputFile.fail();
        }

      private:
        std::filesystem::path m_path;
    };

    /// Append a datapoint record when its value is trivially copyable.
    /// @param records Buffer to extend.
    /// @param dataPoint Datapoint whose current value is serialized.
    /// @param success Set to `false` if the value cannot be serialized.
    /// @note This is a persistence implementation helper.
    inline void appendRecord(std::vector<std::byte> &records, const auto &dataPoint, bool &success)
    {
        const auto value = dataPoint();
        using Value = std::remove_cvref_t<decltype(value)>;
        if constexpr (!std::is_trivially_copyable_v<Value>)
        {
            success = false;
            return;
        }
        const RecordHeader header{ .dataPointId = dataPoint.getId(), .version = dataPoint.getVersion(), .payloadSize = sizeof(Value) };
        append(records, header);
        append(records, value);
    }

    /// Record a datapoint version error, combining it with an existing group version error.
    /// @param error Error value to update.
    /// @note This is a persistence implementation helper.
    inline void setVersionError(SerializationError &error)
    {
        if (error == SerializationError::GroupVersion || error == SerializationError::GroupAndDatapointVersion)
        {
            error = SerializationError::GroupAndDatapointVersion;
        }
        else if (error == SerializationError::None || error == SerializationError::DatapointVersion)
        {
            error = SerializationError::DatapointVersion;
        }
    }

    /// Validate and stage a matching persistence record without updating a datapoint.
    /// @param dataPoint Datapoint whose identifier and version are checked.
    /// @param staged Destination for a validated value.
    /// @param record Stored record metadata.
    /// @param payload Stored value bytes.
    /// @param error Updated when the record cannot be applied.
    /// @param success Set to `false` when the record cannot be applied.
    /// @note This is a persistence implementation helper.
    inline void stageRecord(const auto &dataPoint, auto &staged, const RecordHeader &record, const std::span<const std::byte> payload, SerializationError &error, bool &success)
    {
        if (!dataPoint.matchesId(record.dataPointId))
        {
            return;
        }

        using Value = std::remove_cvref_t<decltype(dataPoint())>;
        if constexpr (!std::is_trivially_copyable_v<Value>)
        {
            success = false;
            error = SerializationError::InvalidFormat;
            return;
        }

        Value value{};
        if (record.version > dataPoint.getVersion())
        {
            success = false;
            setVersionError(error);
            return;
        }
        const bool requiresUpgrade = dataPoint.getVersion() > record.version;
        if (requiresUpgrade && !dataPoint.getIsUpgradeAllowed())
        {
            success = false;
            setVersionError(error);
            return;
        }
        if (payload.size() != sizeof(Value))
        {
            if (!requiresUpgrade || !dataPoint.tryMigrate(record.version, payload, value))
            {
                success = false;
                if (requiresUpgrade)
                {
                    setVersionError(error);
                }
                else
                {
                    error = SerializationError::InvalidFormat;
                }
                return;
            }
        }
        else
        {
            std::memcpy(&value, payload.data(), sizeof(Value));
        }
        if (!DataLayer::Detail::checkValue(value).has_value())
        {
            success = false;
            error = SerializationError::InvalidFormat;
            return;
        }
        staged = value;
    }

    /// Serialize a datapoint collection to a storage backend.
    /// Each value must be trivially copyable; the backend receives a header followed by records
    /// containing datapoint identifiers, versions, and value bytes.
    /// @tparam Backend Backend satisfying @ref StorageBackend.
    /// @tparam Data Tuple-like collection of datapoint accessors.
    /// @param backend Backend that receives the serialized bytes.
    /// @param groupVersionInfo Group version to record in the file header.
    /// @param groupId Group identifier to record in the file header.
    /// @param input Datapoint collection whose current values are serialized.
    /// @return Status with the serialized byte count, or `InvalidFormat` if values cannot be serialized
    /// or the backend write fails.
    template<StorageBackend Backend, typename Data>
    [[nodiscard]] SerializationStatus serialize(Backend &backend, const Version &groupVersionInfo, const uint16_t groupId, Data &input)
    {
        std::vector<std::byte> records;
        bool success = true;
        std::apply([&](const auto &...dataPoints) { (appendRecord(records, dataPoints, success), ...); }, input);
        if (!success)
        {
            return { .result = false, .size = 0, .errorCode = SerializationError::InvalidFormat };
        }

        if (records.size() > std::numeric_limits<uint32_t>::max() || records.size() + sizeof(Header) > MaxPersistenceFileSize)
        {
            return { .result = false, .size = 0, .errorCode = SerializationError::InvalidFormat };
        }
        Header header{ .groupId = groupId, .groupVersion = groupVersionInfo, .checksum = crc32(records), .recordsSize = static_cast<uint32_t>(records.size()) };
        header.headerChecksum = headerCrc(header);
        std::vector<std::byte> output;
        append(output, header);
        output.insert(output.end(), records.begin(), records.end());
        const bool writeSuccess = backend.write(std::span<const std::byte>{ output });
        return { .result = writeSuccess, .size = output.size(), .errorCode = writeSuccess ? SerializationError::None : backendError(backend) };
    }

    /// Validate and deserialize a persistence file from a storage backend.
    /// The complete record set and all matching values are validated before any datapoint is updated.
    /// DLG1 input remains readable. Migration callbacks must not mutate application state.
    /// @tparam Backend Backend satisfying @ref StorageBackend.
    /// @tparam Data Tuple-like collection of datapoint accessors to update.
    /// @param backend Backend containing the serialized bytes.
    /// @param groupVersionInfo Expected current group version.
    /// @param groupId Expected group identifier.
    /// @param input Datapoint collection to update from matching records.
    /// @param allowUpgrade Whether a stored older group version is accepted.
    /// @return Status and byte count, with an error code identifying a failed validation, read,
    /// checksum, group, or version condition.
    template<StorageBackend Backend, typename Data>
    [[nodiscard]] SerializationStatus deserialize(const Backend &backend, const Version &groupVersionInfo, const uint16_t groupId, Data &input, const bool allowUpgrade)
    {
        const auto storedSize = backend.size();
        if (!storedSize || *storedSize < sizeof(LegacyHeader) || *storedSize > MaxPersistenceFileSize)
        {
            return { .result = false, .size = storedSize.value_or(0), .errorCode = backendError(backend) };
        }

        std::vector<std::byte> inputBytes(*storedSize);
        if (!backend.read(inputBytes))
        {
            return { .result = false, .size = 0, .errorCode = backendError(backend) };
        }

        std::array<char, 4> magic{};
        size_t offset = 0;
        if (!read(std::span{ inputBytes }, offset, magic))
        {
            return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::InvalidFormat };
        }
        offset = 0;
        uint16_t storedGroupId{};
        Version storedGroupVersion{};
        uint32_t storedChecksum{};
        if (magic == LegacyMagic)
        {
            LegacyHeader header{};
            if (!read(std::span{ inputBytes }, offset, header))
            {
                return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::InvalidFormat };
            }
            if (header.formatVersion != LegacyFormatVersion)
            {
                return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::UnsupportedVersion };
            }
            storedGroupId = header.groupId;
            storedGroupVersion = header.groupVersion;
            storedChecksum = header.checksum;
        }
        else if (magic == Magic)
        {
            Header header{};
            if (!read(std::span{ inputBytes }, offset, header))
            {
                return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::InvalidFormat };
            }
            if (header.headerChecksum != headerCrc(header))
            {
                return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::ChecksumMismatch };
            }
            if (header.formatVersion != FormatVersion)
            {
                return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::UnsupportedVersion };
            }
            if (header.recordsSize != inputBytes.size() - offset)
            {
                return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::InvalidFormat };
            }
            storedGroupId = header.groupId;
            storedGroupVersion = header.groupVersion;
            storedChecksum = header.checksum;
        }
        else
        {
            return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::InvalidFormat };
        }
        if (storedGroupId != groupId)
        {
            return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::GroupIdMismatch };
        }

        const auto records = std::span<const std::byte>{ inputBytes }.subspan(offset);
        if (storedChecksum != crc32(records))
        {
            return { .result = false, .size = inputBytes.size(), .errorCode = SerializationError::ChecksumMismatch };
        }

        const bool incompatibleGroup = storedGroupVersion > groupVersionInfo || (groupVersionInfo > storedGroupVersion && !allowUpgrade);
        SerializationError error = incompatibleGroup ? SerializationError::GroupVersion : SerializationError::None;
        bool success = !incompatibleGroup;
        auto staged = std::apply([](auto &...dataPoints) { return std::tuple<std::optional<std::remove_cvref_t<decltype(dataPoints())>>...>{}; }, input);
        while (offset < inputBytes.size())
        {
            RecordHeader record{};
            if (!read(std::span{ inputBytes }, offset, record) || inputBytes.size() - offset < record.payloadSize)
            {
                return { .result = false, .size = offset, .errorCode = SerializationError::InvalidFormat };
            }
            const auto payload = std::span<const std::byte>{ inputBytes }.subspan(offset, record.payloadSize);
            offset += record.payloadSize;
            std::apply([&](auto &...dataPoints) { std::apply([&](auto &...values) { (stageRecord(dataPoints, values, record, payload, error, success), ...); }, staged); }, input);
        }
        if (success)
        {
            std::apply(
              [&](auto &...dataPoints) { std::apply([&](auto &...values) { ((values ? static_cast<void>(dataPoints = *values) : static_cast<void>(0)), ...); }, staged); }, input);
        }
        return { .result = success, .size = inputBytes.size(), .errorCode = error };
    }
}// namespace DataLayer::Persistence

/// File-based persistence operation bound to a data collection.
/// @tparam Data Tuple-like collection of datapoint accessors to serialize.
template<typename Data>
struct Serialization
{
    /// Bind the group metadata, persistence path, and datapoints for writing.
    /// @param groupVersionInfo Version recorded in the file header.
    /// @param groupId Identifier recorded in the file header.
    /// @param path Destination file path.
    /// @param input Datapoint collection whose current values are serialized.
    constexpr explicit Serialization(const DataLayer::Version &groupVersionInfo, uint16_t groupId, const std::filesystem::path &path, Data &input)
      : m_dataVariables(input), m_groupVersionInfo(groupVersionInfo), m_groupId(groupId), m_backend(path)
    {}

    /// Serialize the bound datapoints to the configured file.
    /// @return Status and byte count from the serialization operation.
    [[nodiscard]] SerializationStatus write()
    {
        return DataLayer::Persistence::serialize(m_backend, m_groupVersionInfo, m_groupId, m_dataVariables);
    }

  private:
    Data &m_dataVariables;
    DataLayer::Version m_groupVersionInfo;
    uint16_t m_groupId;
    DataLayer::Persistence::FileBackend m_backend;
};

/// File-based persistence operation bound to a data collection.
/// @tparam Data Tuple-like collection of datapoint accessors to deserialize into.
template<typename Data>
struct Deserialization
{
    /// Bind the expected group metadata, source path, datapoints, and upgrade policy.
    /// @param groupVersionInfo Expected current group version.
    /// @param groupId Expected group identifier.
    /// @param path Source file path.
    /// @param input Datapoint collection to update from the file.
    /// @param allowUpgrade Whether group-version upgrades are permitted.
    constexpr explicit Deserialization(const DataLayer::Version &groupVersionInfo, uint16_t groupId, const std::filesystem::path &path, Data &input, bool allowUpgrade)
      : m_dataVariables(input), m_groupVersionInfo(groupVersionInfo), m_groupId(groupId), m_backend(path), m_allowUpgrade(allowUpgrade)
    {}

    /// Deserialize the configured file into the bound datapoints.
    /// @return Status and byte count from the deserialization operation.
    [[nodiscard]] SerializationStatus read()
    {
        return DataLayer::Persistence::deserialize(m_backend, m_groupVersionInfo, m_groupId, m_dataVariables, m_allowUpgrade);
    }

  private:
    Data &m_dataVariables;
    DataLayer::Version m_groupVersionInfo;
    uint16_t m_groupId;
    DataLayer::Persistence::FileBackend m_backend;
    bool m_allowUpgrade;
};
