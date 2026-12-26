#ifdef USE_TRACE_HOOKS
namespace DataLayer::Trace
{
    struct Record;
}

void captureTrace(const DataLayer::Trace::Record &record) noexcept;
#define DATALAYER_TRACE_HOOK(record) captureTrace(record)
#endif

#include <catch2/catch_all.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <coapAdapter.h>
#include <filesystem>
#include <fstream>
#include <include/datalayer.h>
#include <journalBackend.h>
#include <limits>
#include <opcUaAdapter.h>
#include <restJsonAdapter.h>
#include <span>
#include <test/modelTests.h>
#include <utility>

#ifdef USE_IPO_PROCESSORS
void DataLayer::Ipo::Application::updateTestProcessor() noexcept
{
    std::ignore = ipoOutput.set(test().raw);
}
#endif

#ifdef USE_TRACE_HOOKS
namespace
{
    std::array<DataLayer::Trace::Record, 4> traceRecords{};
    size_t traceRecordCount{};
}// namespace

void captureTrace(const DataLayer::Trace::Record &record) noexcept
{
    if (traceRecordCount < traceRecords.size())
    {
        traceRecords[traceRecordCount++] = record;
    }
}
#endif

namespace DataLayer::Migration
{
    bool migrateUpgradableDatapoint(const Version &sourceVersion, std::span<const std::byte> source, std::span<std::byte> destination) noexcept
    {
        if (sourceVersion != Version{ 1, 0, 0 } || source.size() != sizeof(uint32_t) || destination.size() != sizeof(Temperature))
        {
            return false;
        }

        uint32_t raw{};
        std::memcpy(&raw, source.data(), sizeof(raw));
        const Temperature migrated{ .raw = raw, .value = static_cast<float>(raw) / 100.0F };
        std::memcpy(destination.data(), &migrated, sizeof(migrated));
        return true;
    }
}// namespace DataLayer::Migration

static_assert(DataLayer::DataPointSize<std::remove_cvref_t<decltype(DefaultGroup)>>::payloadBytes > 0);
static_assert(
  DataLayer::DataPointSize<std::remove_cvref_t<decltype(DefaultGroup)>>::objectBytes >= DataLayer::DataPointSize<std::remove_cvref_t<decltype(DefaultGroup)>>::payloadBytes);

namespace
{
    constexpr auto EPSILON = 0.1;

    using ByteBuffer = std::vector<std::byte>;

    ByteBuffer readFile(const std::filesystem::path &path)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        const auto size = static_cast<size_t>(input.tellg());
        ByteBuffer bytes(size);
        input.seekg(0);
        input.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return bytes;
    }

    void writeFile(const std::filesystem::path &path, std::span<const std::byte> bytes)
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }

    void refreshChecksum(ByteBuffer &bytes)
    {
        DataLayer::Persistence::Header header{};
        std::memcpy(&header, bytes.data(), sizeof(header));
        header.checksum = DataLayer::Persistence::crc32(std::span<const std::byte>{ bytes }.subspan(sizeof(header)));
        header.recordsSize = static_cast<uint32_t>(bytes.size() - sizeof(header));
        header.headerChecksum = DataLayer::Persistence::headerCrc(header);
        std::memcpy(bytes.data(), &header, sizeof(header));
    }

    void setPersistedGroupId(const std::filesystem::path &path, uint16_t sourceGroupId, uint16_t groupId)
    {
        auto bytes = readFile(path);
        DataLayer::Persistence::Header header{};
        std::memcpy(&header, bytes.data(), sizeof(header));
        header.groupId = groupId;
        std::memcpy(bytes.data(), &header, sizeof(header));

        size_t offset = sizeof(header);
        while (offset < bytes.size())
        {
            DataLayer::Persistence::RecordHeader record{};
            std::memcpy(&record, bytes.data() + offset, sizeof(record));
            record.dataPointId = static_cast<uint16_t>(groupId + (record.dataPointId - sourceGroupId));
            std::memcpy(bytes.data() + offset, &record, sizeof(record));
            offset += sizeof(record) + record.payloadSize;
        }
        refreshChecksum(bytes);
        writeFile(path, bytes);
    }

    ByteBuffer makeFile(uint16_t groupId, DataLayer::Version groupVersion, uint16_t dataPointId, DataLayer::Version dataPointVersion, std::span<const std::byte> payload)
    {
        ByteBuffer records;
        DataLayer::Persistence::RecordHeader record{ .dataPointId = dataPointId, .version = dataPointVersion, .payloadSize = static_cast<uint32_t>(payload.size()) };
        DataLayer::Persistence::append(records, record);
        records.insert(records.end(), payload.begin(), payload.end());

        DataLayer::Persistence::Header header{
            .groupId = groupId, .groupVersion = groupVersion, .checksum = DataLayer::Persistence::crc32(records), .recordsSize = static_cast<uint32_t>(records.size())
        };
        header.headerChecksum = DataLayer::Persistence::headerCrc(header);
        ByteBuffer file;
        DataLayer::Persistence::append(file, header);
        file.insert(file.end(), records.begin(), records.end());
        return file;
    }

    void recordDatapointChange(const Temperature &value, void *context) noexcept
    {
        *static_cast<Temperature *>(context) = value;
    }

    struct MemoryBackend
    {
        std::vector<std::byte> bytes;

        [[nodiscard]] bool write(const std::span<const std::byte> input)
        {
            bytes.assign(input.begin(), input.end());
            return true;
        }

        [[nodiscard]] std::optional<size_t> size() const
        {
            return bytes.empty() ? std::nullopt : std::optional{ bytes.size() };
        }

        [[nodiscard]] bool read(const std::span<std::byte> output) const
        {
            if (output.size() != bytes.size())
            {
                return false;
            }
            std::memcpy(output.data(), bytes.data(), output.size());
            return true;
        }
    };

    struct SimulatedJournalDevice
    {
        static constexpr size_t SlotBytes = 4096;
        std::array<std::array<std::byte, SlotBytes>, 3> slots{};
        mutable size_t calls{};
        size_t failAt{ std::numeric_limits<size_t>::max() };

        SimulatedJournalDevice()
        {
            for (auto &slot : slots)
            {
                slot.fill(std::byte{ 0xff });
            }
        }

        [[nodiscard]] bool read(size_t slot, size_t offset, std::span<std::byte> output) const
        {
            if (calls++ == failAt)
            {
                return false;
            }
            std::ranges::copy(std::span{ slots.at(slot) }.subspan(offset, output.size()), output.begin());
            return true;
        }

        [[nodiscard]] bool erase(size_t slot)
        {
            if (calls++ == failAt)
            {
                return false;
            }
            slots.at(slot).fill(std::byte{ 0xff });
            return true;
        }

        [[nodiscard]] bool program(size_t slot, size_t offset, std::span<const std::byte> input)
        {
            if (calls++ == failAt)
            {
                return false;
            }
            for (size_t i = 0; i < input.size(); ++i)
            {
                slots.at(slot).at(offset + i) &= input[i];
            }
            return true;
        }

        [[nodiscard]] bool flush()
        {
            return calls++ != failAt;
        }
    };

    using TestJournal = DataLayer::Persistence::JournalBackend<SimulatedJournalDevice, 3, SimulatedJournalDevice::SlotBytes>;
    static_assert(DataLayer::Persistence::StorageBackend<TestJournal>);

#if defined(USE_OPCUA_ADAPTER) || defined(USE_COAP_ADAPTER) || defined(USE_REST_JSON_ADAPTER)
    constexpr bool operator==(const Temperature &lhs, const Temperature &rhs);

    template<typename T>
    struct ProtocolValue
    {
        T value{};
    };

    struct ProtocolCodec
    {
        bool failEncode{};
        bool failDecode{};

        template<typename T>
        [[nodiscard]] bool encode(const T &value, ProtocolValue<T> &output) const
        {
            if (failEncode)
            {
                return false;
            }
            output.value = value;
            return true;
        }

        template<typename T>
        [[nodiscard]] bool decode(const ProtocolValue<T> &input, T &value) const
        {
            if (failDecode)
            {
                return false;
            }
            value = input.value;
            return true;
        }
    };

    void testTransportAdapter(const auto &adapter, ProtocolCodec &codec, [[maybe_unused]] DataLayer::Trace::Source source)
    {
        using DataLayer::Transport::Result;
        const auto initial = test();
        const auto initialRange = rangeAlias();
        constexpr Temperature desired{ .raw = 812, .value = 8.12F };

        SECTION("reads and writes typed values through the dispatcher")
        {
            ProtocolValue<Temperature> response{};
#ifdef USE_TRACE_HOOKS
            traceRecordCount = 0;
#endif
            REQUIRE(adapter.template read<Temperature>(test.getId(), response) == Result::ok);
            REQUIRE((response.value == initial));
#ifdef USE_TRACE_HOOKS
            REQUIRE(traceRecordCount == 1);
            REQUIRE(traceRecords[0].source == source);
            REQUIRE(traceRecords[0].kind == DataLayer::Trace::EventKind::Transport);
#endif
            REQUIRE(adapter.template write<Temperature>(test.getId(), ProtocolValue<Temperature>{ desired }) == Result::ok);
            REQUIRE((test() == desired));
            REQUIRE(adapter.template read<Temperature>(DefaultGroupInfo.baseId + 6, response) == Result::ok);
            REQUIRE((response.value == desired));
        }

        SECTION("rejects unreadable, unknown, and mismatched datapoints")
        {
            ProtocolValue<Temperature> response{ desired };
            REQUIRE(adapter.template read<Temperature>(testWithoutDefaultValueWriteOnly.getId(), response) == Result::readRejected);
            REQUIRE(adapter.template read<Temperature>(0xffffffffU, response) == Result::readRejected);
            REQUIRE((response.value == desired));
            ProtocolValue<uint32_t> wrongType{};
            REQUIRE(adapter.template read<uint32_t>(test.getId(), wrongType) == Result::readRejected);
            REQUIRE(adapter.template write<uint32_t>(test.getId(), ProtocolValue<uint32_t>{ 7 }) == Result::writeRejected);
            REQUIRE((test() == initial));
        }

        SECTION("rejects read-only and out-of-range writes")
        {
            const auto readOnly = testWithoutDefaultValue();
            REQUIRE(adapter.template write<Temperature>(testWithoutDefaultValue.getId(), ProtocolValue<Temperature>{ desired }) == Result::writeRejected);
            REQUIRE((testWithoutDefaultValue() == readOnly));
            REQUIRE(adapter.template write<RangeAlias>(rangeAlias.getId(), ProtocolValue<RangeAlias>{ RangeAlias{ 1 } }) == Result::writeRejected);
            REQUIRE(rangeAlias().value == initialRange.value);
        }

        SECTION("surfaces codec failures without writing datapoints")
        {
            ProtocolValue<Temperature> response{};
            codec.failEncode = true;
            REQUIRE(adapter.template read<Temperature>(test.getId(), response) == Result::encodeFailed);
            codec.failDecode = true;
            REQUIRE(adapter.template write<Temperature>(test.getId(), ProtocolValue<Temperature>{ desired }) == Result::invalidPayload);
            REQUIRE((test() == initial));
        }

        test = initial;
        rangeAlias = initialRange;
    }
#endif

    void updateJournalPayload(SimulatedJournalDevice &device, size_t slot, const auto &update)
    {
        constexpr size_t headerOffset = sizeof(uint32_t);
        constexpr size_t payloadOffset = headerOffset + sizeof(DataLayer::Persistence::JournalSlotHeader);
        auto &bytes = device.slots.at(slot);
        DataLayer::Persistence::JournalSlotHeader journal{};
        std::memcpy(&journal, bytes.data() + headerOffset, sizeof(journal));
        ByteBuffer payload(journal.payloadSize);
        std::memcpy(payload.data(), bytes.data() + payloadOffset, payload.size());
        update(payload);
        journal.payloadChecksum = DataLayer::Persistence::crc32(payload);
        journal.headerChecksum = DataLayer::Persistence::journalHeaderCrc(journal);
        std::memcpy(bytes.data() + headerOffset, &journal, sizeof(journal));
        std::memcpy(bytes.data() + payloadOffset, payload.data(), payload.size());
    }

    void countDatapointChange(const Temperature &, void *context) noexcept
    {
        ++*static_cast<size_t *>(context);
    }

    void recordGroupChange(uint32_t dataPointId, void *context) noexcept
    {
        *static_cast<uint32_t *>(context) = dataPointId;
    }

    constexpr bool operator==(const Temperature &lhs, const Temperature &rhs)
    {
        return (lhs.raw == rhs.raw) && (static_cast<double>(std::fabs(lhs.value - rhs.value)) <= EPSILON);
    }

    struct DatapointStateRestore
    {
        using TestValue = std::remove_cvref_t<decltype(test())>;
        using ArrayValue = std::remove_cvref_t<decltype(arrayTest2())>;
        using StructValue = std::remove_cvref_t<decltype(structInStructType())>;

        TestValue testValue{ test() };
        TestValue testWithoutDefaultValueValue{ testWithoutDefaultValue() };
        TestValue testWithoutDefaultValueWriteOnlyValue{ testWithoutDefaultValueWriteOnly() };
        ArrayValue arrayTest2Value{ arrayTest2() };
        StructValue structInStructTypeValue{ structInStructType() };

        ~DatapointStateRestore()
        {
            test = testValue;
            testWithoutDefaultValue = testWithoutDefaultValueValue;
            testWithoutDefaultValueWriteOnly = testWithoutDefaultValueWriteOnlyValue;
            arrayTest2 = arrayTest2Value;
            structInStructType = structInStructTypeValue;
        }
    };
}// namespace

#ifdef USE_OPCUA_ADAPTER
TEST_CASE("OPC UA server adapter")
{
    ProtocolCodec codec;
    DataLayer::OpcUa::Adapter adapter{ Dispatcher, codec };
    testTransportAdapter(adapter, codec, DataLayer::Trace::Source::OpcUa);
}
#endif

#ifdef USE_COAP_ADAPTER
TEST_CASE("CoAP server adapter")
{
    ProtocolCodec codec;
    DataLayer::Coap::Adapter adapter{ Dispatcher, codec };
    testTransportAdapter(adapter, codec, DataLayer::Trace::Source::Coap);
}
#endif

#ifdef USE_REST_JSON_ADAPTER
TEST_CASE("REST JSON server adapter")
{
    ProtocolCodec codec;
    DataLayer::RestJson::Adapter adapter{ Dispatcher, codec };
    testTransportAdapter(adapter, codec, DataLayer::Trace::Source::RestJson);
}
#endif

TEST_CASE("Datapoint API and group updates")
{
    DatapointStateRestore restore;

    SECTION("datapoint default values via get() method")
    {
        constexpr auto EXPECTED = 123.0;
        REQUIRE(test.get().raw == 4711);
        REQUIRE_THAT(test.get().value, Catch::Matchers::WithinRel(EXPECTED, EPSILON));
    }

    SECTION("datapoint default values with () operator")
    {
        constexpr auto EXPECTED = 123.0;
        REQUIRE(test().raw == 4711);
        REQUIRE_THAT(test().value, Catch::Matchers::WithinRel(EXPECTED, EPSILON));
    }

    SECTION("version definition")
    {
        constexpr auto version = test.getVersion();
        STATIC_REQUIRE(version.major == 1);
        STATIC_REQUIRE(version.minor == 0);
        STATIC_REQUIRE(version.build == 22);
    }

    SECTION("datapoint id definition")
    {
        constexpr auto expectedDefaultGroupID = 0x4000;
        constexpr uint16_t expectedDatapointId = 0x4;
        STATIC_REQUIRE(DefaultGroupInfo.baseId == expectedDefaultGroupID);
        REQUIRE(test.getId() == (expectedDefaultGroupID + expectedDatapointId));
    }

    SECTION("datapoint type")
    {
        const auto value = test.get();
        constexpr Temperature expected{};
        static_assert(std::is_same_v<decltype(value), decltype(expected)>);
    }

    SECTION("datapoint access")
    {
        static_assert(std::is_same_v<std::remove_cv_t<decltype(test.TypeAccess)>, Helper::READ_WRITE>);
    }

    SECTION("datapoint read / write")
    {
        const auto initialValue = test.get();
        constexpr auto EXPECTED = 123.0;
        REQUIRE((initialValue == Temperature{ 4711, EXPECTED }));

        // write new data
        constexpr float newValue{ 123.4F };
        constexpr uint32_t newRaw{ 1234U };
        constexpr Temperature newData{ newRaw, newValue };
        std::ignore = test.set(newData);

        // verify data
        const auto newlyWrittenValue = test.get();
        REQUIRE((newlyWrittenValue == Temperature{ newRaw, newValue }));
    }

    SECTION("datapoint change callback")
    {
        Temperature observed{};
        constexpr Temperature expected{ .raw = 9876, .value = 12.5F };

        test.setChangeCallback(recordDatapointChange, &observed);
        REQUIRE(test.set(expected) == DataLayer::Detail::RangeCheck::ok);
        test.clearChangeCallback();

        REQUIRE(observed.raw == expected.raw);
        REQUIRE(observed.value == expected.value);
    }

    SECTION("datapoint change observers")
    {
        std::array<size_t, decltype(test)::ObserverCapacity> notificationCounts{};
        for (auto &notificationCount : notificationCounts)
        {
            REQUIRE(test.addChangeCallback(countDatapointChange, &notificationCount));
        }
        REQUIRE_FALSE(test.addChangeCallback(countDatapointChange, nullptr));

        REQUIRE(test.set(Temperature{ .raw = 9876, .value = 12.5F }) == DataLayer::Detail::RangeCheck::ok);
        for (const auto notificationCount : notificationCounts)
        {
            REQUIRE(notificationCount == 1);
        }

        REQUIRE(test.removeChangeCallback(countDatapointChange, &notificationCounts[0]));
        REQUIRE_FALSE(test.removeChangeCallback(countDatapointChange, &notificationCounts[0]));
        REQUIRE(test.set(Temperature{ .raw = 4321, .value = 21.5F }) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(notificationCounts[0] == 1);
        for (size_t index = 1; index < notificationCounts.size(); ++index)
        {
            REQUIRE(notificationCounts[index] == 2);
        }
        test.clearChangeCallbacks();
    }

    SECTION("group change observers")
    {
        std::array<uint32_t, decltype(DefaultGroupInfo)::ObserverCapacity> observedIds{};
        DefaultGroupInfo.clearChangeCallbacks();
        for (auto &observedId : observedIds)
        {
            REQUIRE(DefaultGroupInfo.addChangeCallback(recordGroupChange, &observedId));
        }
        REQUIRE_FALSE(DefaultGroupInfo.addChangeCallback(recordGroupChange, nullptr));

        REQUIRE(test.set(Temperature{ .raw = 2468, .value = 24.5F }) == DataLayer::Detail::RangeCheck::ok);
        for (const auto observedId : observedIds)
        {
            REQUIRE(observedId == test.getId());
        }

        REQUIRE(DefaultGroupInfo.removeChangeCallback(recordGroupChange, &observedIds[0]));
        REQUIRE_FALSE(DefaultGroupInfo.removeChangeCallback(recordGroupChange, &observedIds[0]));
        DefaultGroupInfo.clearChangeCallbacks();
    }

    SECTION("datapoint name")
    {
        using namespace std::string_literals;
        REQUIRE(test.name == "test"s);
    }

    SECTION("generated model introspection")
    {
        STATIC_REQUIRE(DataLayer::Model::groups.size() == 8);
        STATIC_REQUIRE(DataLayer::Model::datapoints.size() > 0);

        const auto *group = DataLayer::Model::findGroup("DefaultGroup");
        REQUIRE(group != nullptr);
        REQUIRE(group->baseId == DefaultGroupInfo.baseId);

        const auto *datapoint = DataLayer::Model::findDatapoint(test.getId());
        REQUIRE(datapoint != nullptr);
        REQUIRE(datapoint->qualifiedName == "test");
        REQUIRE(datapoint->group == "DefaultGroup");
        REQUIRE(datapoint->type == "Temperature");
        REQUIRE(datapoint->access == DataLayer::Model::Access::ReadWrite);

        const auto *legacyDatapoint = DataLayer::Model::findDatapoint(0x4006);
        REQUIRE(legacyDatapoint == datapoint);
    }

    SECTION("datapoint set via group")
    {
        const auto initialValue = test.get();
        constexpr auto dpId = test.getId();
        Temperature value{};
        REQUIRE(DefaultGroup.getDatapoint(dpId, value));
        REQUIRE(value.raw == initialValue.raw);
        REQUIRE(test().raw == initialValue.raw);
        REQUIRE_THAT(test().value, Catch::Matchers::WithinRel(static_cast<double>(value.value), EPSILON));

        // write new data
        constexpr float newValue{ 321.4F };
        constexpr uint32_t newRaw{ 3214U };
        constexpr Temperature newData{ .raw = newRaw, .value = newValue };

        const auto [success, check] = DefaultGroup.setDatapoint(dpId, newData);
        REQUIRE(success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::ok);
        REQUIRE((test() == Temperature{ newRaw, newValue }));
    }

#ifdef USE_TRANSACTIONAL_UPDATES
    SECTION("atomic group updates commit only after complete validation")
    {
        const auto original = test();
        constexpr Temperature committed{ .raw = 3214, .value = 32.14F };
        constexpr Temperature rejected{ .raw = 9876, .value = 98.76F };

        const auto rejectedBatch =
          DefaultGroup.setDatapointsAtomically(DataLayer::DatapointUpdate{ test.getId(), committed }, DataLayer::DatapointUpdate{ testWithoutDefaultValue.getId(), rejected });
        REQUIRE_FALSE(rejectedBatch.success);
        REQUIRE(rejectedBatch.check == DataLayer::Detail::RangeCheck::notChecked);
        REQUIRE(test() == original);

        const auto committedBatch = DefaultGroup.setDatapointsAtomically(
          DataLayer::DatapointUpdate{ test.getId(), committed }, DataLayer::DatapointUpdate{ testWithoutDefaultValueWriteOnly.getId(), rejected });
        REQUIRE(committedBatch.success);
        REQUIRE(committedBatch.check == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(test() == committed);
        REQUIRE(testWithoutDefaultValueWriteOnly() == rejected);
    }

    SECTION("atomic group updates reject duplicate datapoint IDs")
    {
        const auto original = test();
        constexpr Temperature first{ .raw = 1111, .value = 11.11F };
        constexpr Temperature second{ .raw = 2222, .value = 22.22F };

        const auto result = DefaultGroup.setDatapointsAtomically(DataLayer::DatapointUpdate{ test.getId(), first }, DataLayer::DatapointUpdate{ test.getId(), second });
        REQUIRE_FALSE(result.success);
        REQUIRE(result.check == DataLayer::Detail::RangeCheck::notChecked);
        REQUIRE(test() == original);
    }
#endif
}

TEST_CASE("Datapoint access and dispatch")
{
    DatapointStateRestore restore;

    SECTION("datapoint 'testWithoutDefaultValue' default values via get() method")
    {
        REQUIRE((testWithoutDefaultValue.get() == Temperature{}));
    }

    SECTION("datapoint 'testWithoutDefaultValue' default values with () operator")
    {
        REQUIRE((testWithoutDefaultValue() == Temperature{}));
    }

    SECTION("'testWithoutDefaultValue' version definition")
    {
        constexpr auto version = testWithoutDefaultValue.getVersion();
        STATIC_REQUIRE(version.major == 2);
        STATIC_REQUIRE(version.minor == 10);
        STATIC_REQUIRE(version.build == 223);
    }

    SECTION("datapoint 'testWithoutDefaultValue' access")
    {
        static_assert(std::is_same_v<std::remove_cv_t<decltype(testWithoutDefaultValue.TypeAccess)>, Helper::READ_ONLY>);
    }

    SECTION("'testWithoutDefaultValueWriteOnly' version definition")
    {
        constexpr auto version = testWithoutDefaultValueWriteOnly.getVersion();
        STATIC_REQUIRE(version.major == 0);
        STATIC_REQUIRE(version.minor == 2);
        STATIC_REQUIRE(version.build == 3);
    }

    SECTION("datapoint 'testWithoutDefaultValueWriteOnly' access")
    {
        static_assert(std::is_same_v<std::remove_cv_t<decltype(testWithoutDefaultValueWriteOnly.TypeAccess)>, Helper::WRITE_ONLY>);
    }

    SECTION("datapoint 'testWithoutDefaultValueWriteOnly' can't read")
    {
        constexpr auto dpId = testWithoutDefaultValueWriteOnly.getId();
        Temperature value{};
        REQUIRE(!DefaultGroup.getDatapoint(dpId, value));
    }

    SECTION("datapoint 'testWithoutDefaultValue' set via group")
    {
        const auto initialValue = testWithoutDefaultValue.get();
        constexpr auto dpId = testWithoutDefaultValue.getId();
        Temperature value{};
        REQUIRE(DefaultGroup.getDatapoint(dpId, value));
        REQUIRE((value == initialValue));

        // write new data
        constexpr float newValue{ 321.4F };
        constexpr uint32_t newRaw{ 3214U };
        constexpr Temperature newData{ newRaw, newValue };
        const auto [success, check] = DefaultGroup.setDatapoint(dpId, newData);
        REQUIRE(!success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::notChecked);
    }

    SECTION("datapoint 'testWithoutDefaultValue' access, write anyway")
    {
        constexpr Temperature testValue{ .raw = 444444, .value = 12345.0 };
        static_assert(std::is_same_v<std::remove_cv_t<decltype(testWithoutDefaultValue.TypeAccess)>, Helper::READ_ONLY>);
        REQUIRE(testWithoutDefaultValue.get().raw != testValue.raw);
        testWithoutDefaultValue = testValue;
        REQUIRE((testWithoutDefaultValue.get() == testValue));
    }

    SECTION("datapoint 'testWithoutDefaultValueWriteOnly' access, read anyway")
    {
        static_assert(std::is_same_v<std::remove_cv_t<decltype(testWithoutDefaultValueWriteOnly.TypeAccess)>, Helper::WRITE_ONLY>);
        const auto val = testWithoutDefaultValueWriteOnly();
        REQUIRE((val == Temperature{}));
    }

    SECTION("datapoint dispatcher get() existing")
    {
        Temperature temperatureTest{ .raw = 1234, .value = 11111.F };
        REQUIRE(Dispatcher.getDatapoint(testWithoutDefaultValue.getId(), temperatureTest));
        REQUIRE((testWithoutDefaultValue.get() == temperatureTest));
    }

    SECTION("datapoint dispatcher get() legacy ID")
    {
        constexpr uint32_t legacyId = 0x4006;
        Temperature temperatureTest{};
        REQUIRE(Dispatcher.getDatapoint(legacyId, temperatureTest));
        REQUIRE((test() == temperatureTest));
    }

    SECTION("datapoint dispatcher get() not existing")
    {
        constexpr uint32_t dummyId = 42;
        Temperature temperatureTest{ .raw = 1234, .value = 11111.F };
        REQUIRE(!Dispatcher.getDatapoint(dummyId, temperatureTest));
    }

    SECTION("datapoint dispatcher setDatapoint() not existing")
    {
        constexpr uint32_t dummyId = 42;
        constexpr Temperature temperatureTest{ .raw = 1234, .value = 11111.F };

        constexpr auto ret = DefaultGroup.setDatapoint(dummyId, temperatureTest);
        STATIC_REQUIRE(!ret.success);
        STATIC_REQUIRE(ret.check == DataLayer::Detail::RangeCheck::notChecked);
    }

    SECTION("datapoint dispatcher setDatapoint() existing with READ_ONLY")
    {
        constexpr Temperature temperatureTest{ .raw = 1234, .value = 11111.F };
        const auto [success, check] = DefaultGroup.setDatapoint(testWithoutDefaultValue.getId(), temperatureTest);
        REQUIRE(!success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::notChecked);
    }

    SECTION("datapoint dispatcher setDatapoint() existing with WRITE_ONLY")
    {
        constexpr Temperature temperatureTest{ .raw = 1234, .value = 11111.F };
        Temperature readValue{};
        REQUIRE(!Dispatcher.getDatapoint(testWithoutDefaultValueWriteOnly.getId(), readValue));

        const auto [success, check] = DefaultGroup.setDatapoint(testWithoutDefaultValueWriteOnly.getId(), temperatureTest);
        REQUIRE(success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::ok);
        REQUIRE((testWithoutDefaultValueWriteOnly() == temperatureTest));
    }

    SECTION("datapoint dispatcher setDatapoint() and getDatapoint() existing")
    {
        constexpr Temperature temperatureTest{ .raw = 1234, .value = 11111.F };
        Temperature readValue{};
        REQUIRE(Dispatcher.getDatapoint(test.getId(), readValue));
        const auto [success, check] = DefaultGroup.setDatapoint(test.getId(), temperatureTest);
        REQUIRE(success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::ok);
        REQUIRE((test() == temperatureTest));
    }
}

TEST_CASE("Datapoint serialization and structured values")
{
    DatapointStateRestore restore;

    SECTION("datapoint serialization")
    {
        size_t index = 0;
        constexpr std::array expected = {
            std::byte{ 0x67 }, std::byte{ 0x12 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xf6 }, std::byte{ 0x42 }
        };
        const auto serializedDatapoint = test.serialize();

        REQUIRE(serializedDatapoint.size() == expected.size());
        for (const auto temp : serializedDatapoint)
        {
            REQUIRE(temp == expected.at(index));
            index++;
        }
    }

    SECTION("datapoint deserialization")
    {
        constexpr Temperature temperatureTest{ .raw = 1234, .value = 11111.F };
        const auto serializedDatapoint = test.serialize();
        std::array<std::byte, sizeof(Temperature)> initial{};
        std::ranges::copy(serializedDatapoint, initial.begin());

        test = temperatureTest;
        REQUIRE(test.get().raw == temperatureTest.raw);

        test.deserialize(initial);
        REQUIRE(test.get().raw == restore.testValue.raw);
    }

    SECTION("datapoint 'arrayTest' check correct array initialize")
    {
        constexpr Temperature temperatureTest{ .raw = 5555, .value = 123.0F };
        REQUIRE(arrayTest().size() == 10);
        for (const auto &[raw, value] : arrayTest())
        {
            REQUIRE(raw == temperatureTest.raw);
            REQUIRE(value == temperatureTest.value);
        }
    }

    SECTION("datapoint 'arrayTest2' check correct array initialize")
    {
        const auto val = arrayTest2();
        REQUIRE(val.size() == 10);
        for (const auto &temp : val)
        {
            REQUIRE(temp == 1234);
        }
    }

    SECTION("datapoint 'arrayTest2' dispatcher get() existing")
    {
        using Return = std::remove_cvref_t<decltype(arrayTest2.get())>;
        Return temperatureTest;

        REQUIRE(Dispatcher.getDatapoint(arrayTest2.getId(), temperatureTest));
        REQUIRE((arrayTest2.get() == temperatureTest));
        REQUIRE(arrayTest2.getId() == 7 + DefaultGroupInfo.baseId);
    }

    SECTION("datapoint 'arrayTest' dispatcher get() existing")
    {
        constexpr Temperature expectedTemperature{ .raw = 5555, .value = 123.0F };
        using Return = std::remove_cvref_t<decltype(arrayTest.get())>;
        Return temperatureTest;

        REQUIRE(Dispatcher.getDatapoint(arrayTest.getId(), temperatureTest));
        REQUIRE((arrayTest.get().size() == temperatureTest.size()));
        for (const auto &[raw, value] : temperatureTest)
        {
            REQUIRE(raw == expectedTemperature.raw);
            REQUIRE_THAT(value, Catch::Matchers::WithinRel(static_cast<double>(expectedTemperature.value), EPSILON));
        }
        REQUIRE(arrayTest.getId() == 5 + DefaultGroupInfo.baseId);
    }

    SECTION("datapoint 'arrayTest2' dispatcher get() existing")
    {
        using Return = std::remove_cvref_t<decltype(arrayTest2.get())>;
        Return valueTest;
        int32_t index = 0;
        for (auto &temp : valueTest)
        {
            temp = index;
            ++index;
        }

        const auto ret = DefaultGroup.setDatapoint(arrayTest2.getId(), valueTest);
        REQUIRE(ret.success);
        REQUIRE(ret.check == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(valueTest == arrayTest2.get());
        REQUIRE(arrayTest2.size() == 10);
    }

    SECTION("datapoint 'arrayTest2' get() by index")
    {
        using Return = std::remove_cvref_t<decltype(arrayTest2.get().at(0))>;
        Return valueTest = arrayTest2.get(1);

        REQUIRE(valueTest == 1234);
    }

    SECTION("datapoint 'arrayTest' get() by index")
    {
        constexpr Temperature expectedTemperature{ .raw = 5555, .value = 123.0F };
        auto [raw, value] = arrayTest.get(1);


        REQUIRE(raw == expectedTemperature.raw);
        REQUIRE_THAT(value, Catch::Matchers::WithinRel(static_cast<double>(expectedTemperature.value), EPSILON));
    }

    SECTION("datapoint 'arrayTest2' set() by index")
    {
        const auto expected = arrayTest2.get();
        constexpr size_t changedIndex = 5;
        constexpr int32_t expectedValue = 42;

        arrayTest2.set(changedIndex, expectedValue);
        REQUIRE(arrayTest2.get(changedIndex) != expected.at(changedIndex));
        REQUIRE(arrayTest2.get(changedIndex) == expectedValue);
    }

    SECTION("datapoint array serialization")
    {
        size_t index = 0;
        const auto serializedDatapoint = arrayTest2.serialize();
        constexpr std::array expected = {
            // clang-format off
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }
            // clang-format on
        };

        REQUIRE(serializedDatapoint.size() == expected.size());
        for (const auto temp : serializedDatapoint)
        {
            REQUIRE(temp == expected.at(index));
            index++;
        }
    }

    SECTION("datapoint array deserialization")
    {
        using Return = std::remove_cvref_t<decltype(arrayTest2.get())>;
        constexpr Return valueTest{};
        constexpr std::array expected = {
            // clang-format off
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 },
            std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }, std::byte{ 0xD2 }, std::byte{ 0x04 }, std::byte{ 0x0 }, std::byte{ 0x0 }
            // clang-format on
        };

        std::ignore = arrayTest2.set(valueTest);
        REQUIRE(arrayTest2.get() == valueTest);
        arrayTest2.deserialize(expected);
        REQUIRE(arrayTest2.get() == restore.arrayTest2Value);
    }

    SECTION("datapoint 'structInStructType' with nested structs")
    {
        constexpr Temperature internalTempTest{ .raw = 111, .value = 111.1F };
        constexpr Temperature externalTempTest{ .raw = 222, .value = 222.2F };
        const auto [external, internal] = structInStructType.get();
        REQUIRE(internalTempTest.raw == internal.raw);
        REQUIRE_THAT(internalTempTest.value, Catch::Matchers::WithinRel(static_cast<double>(internal.value), EPSILON));

        REQUIRE(externalTempTest.raw == external.raw);
        REQUIRE_THAT(externalTempTest.value, Catch::Matchers::WithinRel(static_cast<double>(external.value), EPSILON));
    }

    SECTION("set datapoint 'structInStructType' with nested structs")
    {
        constexpr Environment expectedValue{};
        const auto [success, check] = DefaultGroup.setDatapoint(structInStructType.getId(), expectedValue);
        REQUIRE(success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::ok);

        const auto [external, internal] = structInStructType.get();
        REQUIRE(expectedValue.internal.raw == internal.raw);
        REQUIRE_THAT(expectedValue.internal.value, Catch::Matchers::WithinRel(static_cast<double>(internal.value), EPSILON));

        REQUIRE(expectedValue.external.raw == external.raw);
        REQUIRE_THAT(expectedValue.external.value, Catch::Matchers::WithinRel(static_cast<double>(external.value), EPSILON));
    }
}

TEST_CASE("Group persistence and migration")
{
    DatapointStateRestore restore;

    SECTION("group file serialization")
    {
        using namespace std::string_view_literals;
        const auto writeStatus = DefaultGroup.serializeGroup("sample.bin"sv);
        REQUIRE(writeStatus.result);
        REQUIRE(writeStatus.errorCode == SerializationError::None);
        REQUIRE(writeStatus.size == std::filesystem::file_size("sample.bin"sv));
    }

    SECTION("group file deserialization")
    {
        using namespace std::string_view_literals;
        const auto writeStatus = DefaultGroup.serializeGroup("sample.bin"sv);
        REQUIRE(writeStatus.result);
        REQUIRE(writeStatus.errorCode == SerializationError::None);

        const auto readStatus = DefaultGroup.serializeGroup("sample.bin"sv);
        REQUIRE(readStatus.size == std::filesystem::file_size("sample.bin"sv));
        REQUIRE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::None);
    }

    SECTION("group backend serialization")
    {
        static_assert(DataLayer::Persistence::StorageBackend<MemoryBackend>);
        MemoryBackend backend;
        const auto expected = test();

        const auto writeStatus = DefaultGroup.serializeGroup(backend);
        REQUIRE(writeStatus.result);
        REQUIRE(writeStatus.size == backend.bytes.size());

        std::ignore = test.set(Temperature{ .raw = 9876, .value = 98.76F });
        const auto readStatus = DefaultGroup.deserializeGroup(backend);
        REQUIRE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::None);
        REQUIRE((test() == expected));
    }

    SECTION("group file deserialization rejects corrupt payload")
    {
        using namespace std::string_view_literals;
        REQUIRE(DefaultGroup.serializeGroup("sample.bin"sv).result);

        std::fstream file("sample.bin", std::ios::binary | std::ios::in | std::ios::out);
        file.seekp(-1, std::ios::end);
        constexpr char corruptByte{ 0 };
        file.write(&corruptByte, 1);
        file.close();

        const auto readStatus = DefaultGroup.deserializeGroup("sample.bin"sv);
        REQUIRE_FALSE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::ChecksumMismatch);
    }

    SECTION("group file deserialization rejects an unavailable file")
    {
        std::filesystem::remove("missing.bin");

        const auto [result, size, errorCode] = DefaultGroup.deserializeGroup("missing.bin");
        REQUIRE_FALSE(result);
        REQUIRE(size == 0);
        REQUIRE(errorCode == SerializationError::InvalidFormat);
    }

    SECTION("group file deserialization rejects a byte-swapped format version")
    {
        REQUIRE(DefaultGroup.serializeGroup("sample.bin").result);
        auto bytes = readFile("sample.bin");
        DataLayer::Persistence::Header header{};
        std::memcpy(&header, bytes.data(), sizeof(header));
        header.formatVersion = std::byteswap(header.formatVersion);
        std::memcpy(bytes.data(), &header, sizeof(header));
        writeFile("sample.bin", bytes);

        const auto readStatus = DefaultGroup.deserializeGroup("sample.bin");
        REQUIRE_FALSE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::ChecksumMismatch);
    }

    SECTION("group file deserialization rejects truncated records with a valid checksum")
    {
        REQUIRE(DefaultGroup.serializeGroup("sample.bin").result);
        auto bytes = readFile("sample.bin");
        bytes.resize(bytes.size() - 1);
        refreshChecksum(bytes);
        writeFile("sample.bin", bytes);

        const auto readStatus = DefaultGroup.deserializeGroup("sample.bin");
        REQUIRE_FALSE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::InvalidFormat);
    }

    SECTION("group file deserialization rejects oversized record lengths with a valid checksum")
    {
        REQUIRE(DefaultGroup.serializeGroup("sample.bin").result);
        auto bytes = readFile("sample.bin");
        DataLayer::Persistence::RecordHeader record{};
        std::memcpy(&record, bytes.data() + sizeof(DataLayer::Persistence::Header), sizeof(record));
        record.payloadSize = static_cast<uint32_t>(bytes.size());
        std::memcpy(bytes.data() + sizeof(DataLayer::Persistence::Header), &record, sizeof(record));
        refreshChecksum(bytes);
        writeFile("sample.bin", bytes);

        const auto readStatus = DefaultGroup.deserializeGroup("sample.bin");
        REQUIRE_FALSE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::InvalidFormat);
    }

    SECTION("partial replacement file does not replace a valid persistence file")
    {
        constexpr Temperature expected{ .raw = 4711, .value = 123.0F };
        REQUIRE(DefaultGroup.serializeGroup("sample.bin").result);
        std::ignore = test.set(Temperature{ .raw = 9999, .value = 99.9F });

        constexpr auto interruptedWrite = std::array{ std::byte{ 0x44 }, std::byte{ 0x4C } };
        writeFile("sample.bin.tmp", interruptedWrite);

        const auto readStatus = DefaultGroup.deserializeGroup("sample.bin");
        std::filesystem::remove("sample.bin.tmp");
        REQUIRE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::None);
        REQUIRE(test().raw == expected.raw);
        REQUIRE(test().value == expected.value);
    }

    SECTION("datapoint migration restores an older payload shape")
    {
        constexpr uint32_t legacyRaw = 4321;
        const auto legacyPayload = std::as_bytes(std::span{ &legacyRaw, 1 });
        const auto bytes = makeFile(AllowUpgradeGroupInfo.baseId, DataLayer::Version{ 1, 0, 0 }, UpgradableDatapoint.getId(), DataLayer::Version{ 1, 0, 0 }, legacyPayload);
        writeFile("migration.bin", bytes);

        UpgradableDatapoint = Temperature{};
        const auto readStatus = AllowUpgradeGroup.deserializeGroup("migration.bin");
        REQUIRE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::None);
        REQUIRE(UpgradableDatapoint().raw == legacyRaw);
        REQUIRE(UpgradableDatapoint().value == Catch::Approx(43.21F));
    }

    SECTION("record-byte fuzzing detects every single-byte payload corruption")
    {
        REQUIRE(DefaultGroup.serializeGroup("sample.bin").result);
        const auto original = readFile("sample.bin");
        constexpr auto recordOffset = sizeof(DataLayer::Persistence::Header);

        for (size_t index = recordOffset; index < original.size(); ++index)
        {
            auto mutated = original;
            mutated[index] ^= std::byte{ 0x01 };
            writeFile("sample.bin", mutated);

            const auto readStatus = DefaultGroup.deserializeGroup("sample.bin");
            REQUIRE_FALSE(readStatus.result);
            REQUIRE(readStatus.errorCode == SerializationError::ChecksumMismatch);
        }
    }

    SECTION("generated model persistence round-trips varied values")
    {
        for (uint32_t iteration = 1; iteration <= 16; ++iteration)
        {
            const Temperature expectedTemperature{ .raw = iteration * 97U, .value = static_cast<float>(iteration) * 1.25F };
            std::array<int32_t, 10> expectedArray{};
            for (size_t index = 0; index < expectedArray.size(); ++index)
            {
                expectedArray[index] = static_cast<int32_t>(iteration * 100U + index);
            }
            REQUIRE(test.set(expectedTemperature) == DataLayer::Detail::RangeCheck::ok);
            REQUIRE(arrayTest2.set(expectedArray) == DataLayer::Detail::RangeCheck::ok);
            REQUIRE(DefaultGroup.serializeGroup("round-trip.bin").result);

            std::ignore = test.set(Temperature{});
            std::ignore = arrayTest2.set({});

            const auto readStatus = DefaultGroup.deserializeGroup("round-trip.bin");
            REQUIRE(readStatus.result);
            REQUIRE(readStatus.errorCode == SerializationError::None);
            REQUIRE(test().raw == expectedTemperature.raw);
            REQUIRE(test().value == expectedTemperature.value);
            REQUIRE(arrayTest2() == expectedArray);
        }
    }
}

TEST_CASE("Persistence compatibility and range checks")
{
    DatapointStateRestore restore;

    SECTION("read serialized file to restore saved datapoint data")
    {
        using namespace std::string_view_literals;

        const auto [result, size, errorCode] = DefaultGroup.serializeGroup("sample.bin"sv);
        REQUIRE(result);
        REQUIRE(errorCode == SerializationError::None);

        // write new data
        constexpr Temperature newData{ 1234U, 123.4F };
        std::ignore = test.set(newData);
        REQUIRE((test() == newData));

        constexpr Temperature testValue{ .raw = 444444, .value = 12345.0 };
        testWithoutDefaultValue = testValue;
        REQUIRE((testWithoutDefaultValue() == testValue));

        const auto readStatus = DefaultGroup.deserializeGroup("sample.bin"sv);
        REQUIRE(readStatus.size == size);
        REQUIRE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::None);

        REQUIRE(test().raw == restore.testValue.raw);
        REQUIRE(testWithoutDefaultValue().raw == restore.testWithoutDefaultValueValue.raw);
    }

    SECTION("deserialization with other datapoint versions")
    {
        using namespace std::string_view_literals;

        const auto [writeResult, writeSize, writeErrorCode] = DefaultGroup.serializeGroup("sample.bin"sv);
        REQUIRE(writeResult);
        REQUIRE(writeErrorCode == SerializationError::None);
        setPersistedGroupId("sample.bin", DefaultGroupInfo.baseId, SecondGroupInfo.baseId);

        const auto [readResult, readSize, readErrorCode] = SecondGroup.deserializeGroup("sample.bin"sv);
        REQUIRE(readSize == writeSize);
        REQUIRE_FALSE(readResult);
        REQUIRE(readErrorCode == SerializationError::DatapointVersion);
    }

    SECTION("test for error in different group version")
    {
        using namespace std::string_view_literals;

        const auto [writeResult, writeSize, writeErrorCode] = OldGroup.serializeGroup("oldGroupSample.bin"sv);
        REQUIRE(writeResult);
        REQUIRE(writeErrorCode == SerializationError::None);
        setPersistedGroupId("oldGroupSample.bin", OldGroupInfo.baseId, NewerGroupInfo.baseId);

        const auto [readResult, readSize, readErrorCode] = NewerGroup.deserializeGroup("oldGroupSample.bin"sv);
        REQUIRE(readSize == writeSize);
        REQUIRE_FALSE(readResult);
        REQUIRE(readErrorCode == SerializationError::GroupVersion);
    }

    SECTION("test for error in different group and datapoint versions")
    {
        using namespace std::string_view_literals;

        const auto [writeResult, writeSize, writeErrorCode] = OldGroup.serializeGroup("oldGroupSample.bin"sv);
        REQUIRE(writeResult);
        REQUIRE(writeErrorCode == SerializationError::None);
        setPersistedGroupId("oldGroupSample.bin", OldGroupInfo.baseId, NewerGroupAndDatapointInfo.baseId);

        const auto [readResult, readSize, readErrorCode] = NewerGroupAndDatapoint.deserializeGroup("oldGroupSample.bin"sv);
        REQUIRE(readSize == writeSize);
        REQUIRE_FALSE(readResult);
        REQUIRE(readErrorCode == SerializationError::GroupAndDatapointVersion);
    }

    SECTION("test for none error after update")
    {
        using namespace std::string_view_literals;

        const auto [writeResult, writeSize, writeErrorCode] = OldGroup.serializeGroup("oldGroupSample.bin"sv);
        REQUIRE(writeResult);
        REQUIRE(writeErrorCode == SerializationError::None);
        setPersistedGroupId("oldGroupSample.bin", OldGroupInfo.baseId, AllowUpgradeGroupInfo.baseId);

        const auto [readResult, readSize, readErrorCode] = AllowUpgradeGroup.deserializeGroup("oldGroupSample.bin"sv);
        REQUIRE(readSize == writeSize);
        REQUIRE(readResult);
        REQUIRE(readErrorCode == SerializationError::None);
    }

    SECTION("test for not read all bytes")
    {
        using namespace std::string_view_literals;

        const auto writeStatus = OldGroupMultipleDatapoint.serializeGroup("OldGroupMultipleDatapoint.bin"sv);
        REQUIRE(writeStatus.result);
        REQUIRE(writeStatus.errorCode == SerializationError::None);

        const auto readStatus = NewerGroup.deserializeGroup("OldGroupMultipleDatapoint.bin"sv);
        REQUIRE_FALSE(readStatus.result);
        REQUIRE(readStatus.errorCode == SerializationError::GroupIdMismatch);
    }

    SECTION("getIsUpgradeAllowed returns false for default datapoint")
    {
        static_assert(test.getIsUpgradeAllowed() == false);
        static_assert(testWithoutDefaultValue.getIsUpgradeAllowed() == false);
    }

    SECTION("getIsUpgradeAllowed returns true for upgradable datapoint")
    {
        static_assert(UpgradableDatapoint.getIsUpgradeAllowed() == true);
    }

    SECTION("RangeAlias set returns underflow for value below minimum")
    {
        constexpr auto result = rangeAlias.set(RangeAlias{ 5 });
        STATIC_REQUIRE(result == DataLayer::Detail::RangeCheck::underflow);
    }

    SECTION("RangeAlias set returns overflow for value above maximum")
    {
        constexpr auto result = rangeAlias.set(RangeAlias{ 200 });
        STATIC_REQUIRE(result == DataLayer::Detail::RangeCheck::overflow);
    }

    SECTION("RangeAlias set returns ok for value within range")
    {
        const auto result = rangeAlias.set(RangeAlias{ 50 });
        REQUIRE(result == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(rangeAlias().value == 50);
    }

    SECTION("RangeAlias set at minimum boundary returns ok")
    {
        const auto result = rangeAlias.set(RangeAlias{ 10 });
        REQUIRE(result == DataLayer::Detail::RangeCheck::ok);
    }

    SECTION("RangeAlias set at maximum boundary returns ok")
    {
        const auto result = rangeAlias.set(RangeAlias{ 100 });
        REQUIRE(result == DataLayer::Detail::RangeCheck::ok);
    }

    SECTION("RangeAlias underflow does not modify stored value")
    {
        std::ignore = rangeAlias.set(RangeAlias{ 50 });
        const auto before = rangeAlias().value;
        std::ignore = rangeAlias.set(RangeAlias{ 1 });
        REQUIRE(rangeAlias().value == before);
    }

    SECTION("RangeAlias overflow does not modify stored value")
    {
        std::ignore = rangeAlias.set(RangeAlias{ 50 });
        const auto before = rangeAlias().value;
        std::ignore = rangeAlias.set(RangeAlias{ 999 });
        REQUIRE(rangeAlias().value == before);
    }

    SECTION("SteppedAlias rejects values outside its configured step")
    {
        REQUIRE(steppedAlias.set(SteppedAlias{ 4 }) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(steppedAlias.set(SteppedAlias{ 5 }) == DataLayer::Detail::RangeCheck::stepMismatch);
    }

    SECTION("ModeAlias accepts only configured values")
    {
        REQUIRE(modeAlias.set(ModeAlias{ 3 }) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(modeAlias.set(ModeAlias{ 4 }) == DataLayer::Detail::RangeCheck::notAllowed);
    }

    SECTION("LabelAlias validates length and constexpr glob patterns")
    {
        REQUIRE(labelAlias.set(LabelAlias{ "AB" }) == DataLayer::Detail::RangeCheck::lengthUnderflow);
        REQUIRE(labelAlias.set(LabelAlias{ "ABCDEFG" }) == DataLayer::Detail::RangeCheck::lengthOverflow);
        REQUIRE(labelAlias.set(LabelAlias{ "B123" }) == DataLayer::Detail::RangeCheck::patternMismatch);
        REQUIRE(labelAlias.set(LabelAlias{ "A123" }) == DataLayer::Detail::RangeCheck::ok);
    }
}

TEST_CASE("Datapoint dispatcher and round trips")
{
    DatapointStateRestore restore;

    SECTION("dispatcher setDatapoint() fan-out to datapoint")
    {
        constexpr Temperature newValue{ .raw = 7777, .value = 77.7F };
        const auto [success, check] = Dispatcher.setDatapoint(test.getId(), newValue);
        REQUIRE(success);
        REQUIRE(check == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(test().raw == newValue.raw);
    }

    SECTION("dispatcher setDatapoint() returns failure for unknown id")
    {
        constexpr uint32_t unknownId = 0xFFFF;
        constexpr Temperature dummyValue{};
        constexpr auto ret = Dispatcher.setDatapoint(unknownId, dummyValue);
        REQUIRE(!ret.success);
    }

#ifdef USE_IPO_PROCESSORS
    SECTION("on-change IPO processor runs once after an input write")
    {
        constexpr Temperature input{ .raw = 3141, .value = 31.41F };
        REQUIRE(DataLayer::Ipo::TestProcessor::initialize());
        REQUIRE_FALSE(DataLayer::Ipo::TestProcessor::processIfChanged());

        std::ignore = test.set(input);
        REQUIRE(DataLayer::Ipo::TestProcessor::processIfChanged());
        REQUIRE(ipoOutput() == input.raw);
        REQUIRE_FALSE(DataLayer::Ipo::TestProcessor::processIfChanged());
    }
#endif

#ifdef USE_TRACE_HOOKS
    SECTION("trace hooks report rejected and range-invalid writes")
    {
        traceRecordCount = 0;
        constexpr uint32_t unknownId = 0xFFFF;
        constexpr Temperature temperature{};

        REQUIRE_FALSE(Dispatcher.setDatapoint(unknownId, temperature).success);
        REQUIRE(traceRecordCount == 1);
        REQUIRE(traceRecords[0].kind == DataLayer::Trace::EventKind::WriteRejected);
        REQUIRE(traceRecords[0].source == DataLayer::Trace::Source::Core);
        REQUIRE(traceRecords[0].identifier == unknownId);

        std::ignore = rangeAlias.set(RangeAlias{ 1 });
        REQUIRE(traceRecordCount == 2);
        REQUIRE(traceRecords[1].kind == DataLayer::Trace::EventKind::RangeRejected);
        REQUIRE(traceRecords[1].identifier == rangeAlias.getId());
        REQUIRE(traceRecords[1].detail == static_cast<uint32_t>(DataLayer::Detail::RangeCheck::underflow));
    }
#endif

    SECTION("arrayTest serialize and deserialize roundtrip")
    {
        const auto initialValue = arrayTest.get();
        const auto serializedView = arrayTest.serialize();
        std::array<std::byte, sizeof(decltype(arrayTest()))> serialized{};
        std::ranges::copy(serializedView, serialized.begin());

        // overwrite with zeroed array
        constexpr std::array<Temperature, 10> zeroed{};
        std::ignore = arrayTest.set(zeroed);

        arrayTest.deserialize(serialized);
        for (size_t i = 0; i < initialValue.size(); ++i)
        {
            REQUIRE(arrayTest.get(i).raw == initialValue.at(i).raw);
            REQUIRE(arrayTest.get(i).value == initialValue.at(i).value);
        }
    }

    SECTION("structInStructType serialize and deserialize roundtrip")
    {
        const auto initialValue = structInStructType.get();
        const auto serialized = structInStructType.serialize();

        // overwrite with default-constructed Environment
        constexpr Environment zeroed{};
        const auto [success, check] = DefaultGroup.setDatapoint(structInStructType.getId(), zeroed);
        REQUIRE(success);
        REQUIRE(structInStructType.get().internal.raw == 0);

        structInStructType.deserialize(serialized);
        REQUIRE(structInStructType.get().internal.raw != initialValue.internal.raw);
        REQUIRE(structInStructType.get().external.raw != initialValue.external.raw);
    }
}

TEST_CASE("Persistence recovery and transactional restore")
{
    const auto original = test();
    const auto originalArray = arrayTest2();
    constexpr Temperature saved{ .raw = 200, .value = 2.0F };
    constexpr Temperature changed{ .raw = 300, .value = 3.0F };

    SECTION("legacy DLG1 records remain readable")
    {
        MemoryBackend backend;
        REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(backend).result);
        DataLayer::Persistence::Header current{};
        std::memcpy(&current, backend.bytes.data(), sizeof(current));
        const DataLayer::Persistence::LegacyHeader legacy{ .groupId = current.groupId, .groupVersion = current.groupVersion, .checksum = current.checksum };
        ByteBuffer bytes;
        DataLayer::Persistence::append(bytes, legacy);
        const auto currentSize = sizeof(current);
        bytes.insert(bytes.end(), std::next(backend.bytes.begin(), static_cast<ByteBuffer::difference_type>(currentSize)), backend.bytes.end());
        backend.bytes = std::move(bytes);
        REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.deserializeGroup(backend).result);
        REQUIRE((test() == saved));
    }

    SECTION("late malformed record never applies earlier values")
    {
        MemoryBackend backend;
        REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(backend).result);
        size_t offset = sizeof(DataLayer::Persistence::Header);
        size_t lastOffset = offset;
        while (offset < backend.bytes.size())
        {
            lastOffset = offset;
            DataLayer::Persistence::RecordHeader record{};
            std::memcpy(&record, std::span{ backend.bytes }.subspan(offset).data(), sizeof(record));
            offset += sizeof(record) + record.payloadSize;
        }
        DataLayer::Persistence::RecordHeader last{};
        std::memcpy(&last, std::span{ backend.bytes }.subspan(lastOffset).data(), sizeof(last));
        last.payloadSize = static_cast<uint32_t>(backend.bytes.size());
        std::memcpy(std::span{ backend.bytes }.subspan(lastOffset).data(), &last, sizeof(last));
        refreshChecksum(backend.bytes);
        REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
        const auto beforeArray = arrayTest2();
        const auto status = DefaultGroup.deserializeGroup(backend);
        REQUIRE_FALSE(status.result);
        REQUIRE(status.errorCode == SerializationError::InvalidFormat);
        REQUIRE((test() == changed));
        REQUIRE(arrayTest2() == beforeArray);
    }

    SECTION("corrupted header is detected before group identity")
    {
        MemoryBackend backend;
        REQUIRE(DefaultGroup.serializeGroup(backend).result);
        DataLayer::Persistence::Header header{};
        std::memcpy(&header, backend.bytes.data(), sizeof(header));
        ++header.groupId;
        std::memcpy(backend.bytes.data(), &header, sizeof(header));
        const auto status = DefaultGroup.deserializeGroup(backend);
        REQUIRE_FALSE(status.result);
        REQUIRE(status.errorCode == SerializationError::ChecksumMismatch);
    }

    SECTION("unsupported file version is reported without updating values")
    {
        MemoryBackend backend;
        REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(backend).result);
        DataLayer::Persistence::Header header{};
        std::memcpy(&header, backend.bytes.data(), sizeof(header));
        ++header.formatVersion;
        header.headerChecksum = DataLayer::Persistence::headerCrc(header);
        std::memcpy(backend.bytes.data(), &header, sizeof(header));
        REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
        const auto status = DefaultGroup.deserializeGroup(backend);
        REQUIRE_FALSE(status.result);
        REQUIRE(status.errorCode == SerializationError::UnsupportedVersion);
        REQUIRE((test() == changed));
    }

    SECTION("rotating slots recover the preceding intact record")
    {
        SimulatedJournalDevice device;
        TestJournal journal{ device };
        for (uint32_t i = 1; i <= 4; ++i)
        {
            REQUIRE(test.set(Temperature{ .raw = i, .value = static_cast<float>(i) }) == DataLayer::Detail::RangeCheck::ok);
            REQUIRE(DefaultGroup.serializeGroup(journal).result);
        }
        constexpr size_t payloadOffset = sizeof(uint32_t) + sizeof(DataLayer::Persistence::JournalSlotHeader);
        device.slots[0][payloadOffset + sizeof(DataLayer::Persistence::Header)] ^= std::byte{ 1 };
        REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.deserializeGroup(journal).result);
        REQUIRE(test().raw == 3);
    }

    SECTION("a newer unsupported record is never rolled back")
    {
        SimulatedJournalDevice device;
        TestJournal journal{ device };
        REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(journal).result);
        REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(journal).result);
        updateJournalPayload(device, 1, [](ByteBuffer &payload) {
            DataLayer::Persistence::Header header{};
            std::memcpy(&header, payload.data(), sizeof(header));
            ++header.formatVersion;
            header.headerChecksum = DataLayer::Persistence::headerCrc(header);
            std::memcpy(payload.data(), &header, sizeof(header));
        });
        const auto status = DefaultGroup.deserializeGroup(journal);
        REQUIRE_FALSE(status.result);
        REQUIRE(status.errorCode == SerializationError::UnsupportedVersion);
        REQUIRE((test() == changed));
    }

    SECTION("inconsistent journal sequence is treated as corruption")
    {
        SimulatedJournalDevice device;
        TestJournal journal{ device };
        REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(journal).result);
        REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(journal).result);
        DataLayer::Persistence::JournalSlotHeader header{};
        constexpr auto offset = sizeof(uint32_t);
        std::memcpy(&header, std::span{ device.slots.at(1) }.subspan(offset).data(), sizeof(header));
        ++header.sequence;
        header.headerChecksum = DataLayer::Persistence::journalHeaderCrc(header);
        std::memcpy(std::span{ device.slots.at(1) }.subspan(offset).data(), &header, sizeof(header));
        REQUIRE(DefaultGroup.deserializeGroup(journal).result);
        REQUIRE((test() == saved));
    }

    SECTION("a newer incompatible group or datapoint is never rolled back")
    {
        for (const bool incompatibleGroup : { true, false })
        {
            SimulatedJournalDevice device;
            TestJournal journal{ device };
            REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
            REQUIRE(DefaultGroup.serializeGroup(journal).result);
            REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
            REQUIRE(DefaultGroup.serializeGroup(journal).result);
            updateJournalPayload(device, 1, [incompatibleGroup](ByteBuffer &payload) {
                if (incompatibleGroup)
                {
                    DataLayer::Persistence::Header header{};
                    std::memcpy(&header, payload.data(), sizeof(header));
                    header.groupVersion.major = std::numeric_limits<uint32_t>::max();
                    header.headerChecksum = DataLayer::Persistence::headerCrc(header);
                    std::memcpy(payload.data(), &header, sizeof(header));
                }
                else
                {
                    DataLayer::Persistence::RecordHeader record{};
                    constexpr auto offset = sizeof(DataLayer::Persistence::Header);
                    std::memcpy(&record, std::span{ payload }.subspan(offset).data(), sizeof(record));
                    record.version.major = std::numeric_limits<uint32_t>::max();
                    std::memcpy(std::span{ payload }.subspan(offset).data(), &record, sizeof(record));
                    refreshChecksum(payload);
                }
            });
            const auto status = DefaultGroup.deserializeGroup(journal);
            REQUIRE_FALSE(status.result);
            REQUIRE(status.errorCode == (incompatibleGroup ? SerializationError::GroupVersion : SerializationError::DatapointVersion));
            REQUIRE((test() == changed));
        }
    }

    SECTION("device read errors are not mistaken for corruption")
    {
        SimulatedJournalDevice device;
        TestJournal journal{ device };
        REQUIRE(DefaultGroup.serializeGroup(journal).result);
        device.failAt = device.calls + 3;
        const auto status = DefaultGroup.deserializeGroup(journal);
        REQUIRE_FALSE(status.result);
        REQUIRE(status.errorCode == SerializationError::StorageFailure);
    }

    SECTION("interrupted writes retain a committed record")
    {
        SimulatedJournalDevice initial;
        TestJournal first{ initial };
        REQUIRE(test.set(saved) == DataLayer::Detail::RangeCheck::ok);
        REQUIRE(DefaultGroup.serializeGroup(first).result);
        constexpr size_t InterruptedWriteCount = 15;
        for (size_t operation = 0; operation < InterruptedWriteCount; ++operation)
        {
            auto device = initial;
            device.failAt = device.calls + operation;
            TestJournal journal{ device };
            REQUIRE(test.set(changed) == DataLayer::Detail::RangeCheck::ok);
            const auto writeStatus = DefaultGroup.serializeGroup(journal);
            REQUIRE_FALSE(writeStatus.result);
            REQUIRE(writeStatus.errorCode == SerializationError::StorageFailure);
            device.failAt = std::numeric_limits<size_t>::max();
            REQUIRE(DefaultGroup.deserializeGroup(journal).result);
            REQUIRE((test() == (operation <= 12 ? saved : changed)));
        }
    }

    test = original;
    arrayTest2 = originalArray;
}
