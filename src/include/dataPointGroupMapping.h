#pragma once
#ifdef USE_TRANSACTIONAL_UPDATES
#include <array>
#endif
#include <cstddef>
#include <cstdint>
#include <detail.h>
#ifdef USE_FILE_PERSISTENCE
#include <serialization.h>
#endif
#include <trace.h>
#include <tuple>

namespace DataLayer
{
    template<typename... GroupInfos>
    struct Dispatcher;

#ifdef USE_TRANSACTIONAL_UPDATES
    /** @brief Datapoint identifier and value for a transactional group update.
     *  @tparam T Type of the referenced value.
     */
    template<typename T>
    struct DatapointUpdate
    {
        /** @brief Current or legacy datapoint ID to update. */
        uint32_t dataPointId;
        /** @brief Value to validate and commit. */
        const T &value;
    };

    /** @brief Deduction guide for DatapointUpdate. */
    template<typename T>
    DatapointUpdate(uint32_t, const T &) -> DatapointUpdate<T>;
#endif

    /** @brief Size information for a group datapoint mapping. */
    template<typename Mapping>
    struct DataPointSize;

    /**
     * @brief Maps datapoints belonging to one group.
     * @tparam GroupInfo Group metadata type.
     * @tparam Datapoints Datapoint objects in the group.
     */
    template<typename GroupInfo, typename... Datapoints>
    struct GroupDataPointMapping
    {
        /** @brief Tuple type holding references to mapped datapoints. */
        using ArgsT = std::tuple<Datapoints &...>;
        /** @brief References to the mapped datapoint objects. */
        ArgsT datapoints;
        /** @brief Reference to the group's metadata. */
        GroupInfo &group;

        /** @brief Default construction. */
        consteval GroupDataPointMapping() = default;

        /** @brief Constructs a mapping for a group and its datapoints.
         *  @param inputGroup Group metadata.
         *  @param dps Datapoint objects.
         */
        consteval explicit GroupDataPointMapping(GroupInfo &inputGroup, Datapoints &...dps) : datapoints(dps...), group(inputGroup)
        {}

        /** @brief Prints datapoint names and IDs when formatted output support is enabled. */
        void printDatapoints() const
        {
#ifdef USE_FMT
            fmt::print("Group: {}\n", group.name);
            std::apply([&](const auto &...args) { ((fmt::print("{}: {:#06x}\n", args.name, args.getId())), ...); }, datapoints);
#endif
        }

        /** @brief Writes a value through a matching datapoint ID.
         *  @tparam T Value type.
         *  @param dataPointId Current or legacy datapoint ID.
         *  @param value Value to validate and store.
         *  @return Success and range-check information.
         */
        template<typename T>
        [[nodiscard]] constexpr Detail::CheckResult setDatapoint(uint32_t dataPointId, const T &value) const
        {
            const auto result = setDatapointWithoutTrace(dataPointId, value);
#ifdef USE_TRACE_HOOKS
            traceRejectedWrite(dataPointId, result);
#endif
            return result;
        }

        /** @brief Reads a value through a matching datapoint ID.
         *  @tparam T Requested value type.
         *  @param dataPointId Current or legacy datapoint ID.
         *  @param value Destination populated when the ID and type match.
         *  @return true if a readable matching datapoint supplied the value.
         */
        template<typename T>
        [[nodiscard]] constexpr bool getDatapoint(uint32_t dataPointId, T &value) const
        {
            return std::apply(
              [&](const auto &...args) {
                  bool ret = false;

                  ((args.matchesId(dataPointId) && (getter(value, args, ret))) || ... || false);

                  return ret;
              },
              datapoints);
        }

#ifdef USE_TRANSACTIONAL_UPDATES

        /** @brief Validates and commits multiple datapoint writes atomically.
         *  @tparam Updates DatapointUpdate types.
         *  @param updates Datapoint ID/value pairs to apply.
         *  @return Success and range-check information; failures leave datapoints unchanged.
         */
        template<typename... Updates>
            requires(sizeof...(Updates) > 0)
        [[nodiscard]] constexpr Detail::CheckResult setDatapointsAtomically(const Updates &...updates) const
        {
            const std::array dataPointIds{ updates.dataPointId... };
            for (size_t index = 0; index < dataPointIds.size(); ++index)
            {
                for (size_t comparison = index + 1; comparison < dataPointIds.size(); ++comparison)
                {
                    if (dataPointIds[index] == dataPointIds[comparison])
                    {
                        return { .success = false, .check = Detail::RangeCheck::notChecked };
                    }
                }
            }

            auto check = Detail::RangeCheck::notChecked;
            if (!(validateUpdate(updates, check) && ...))
            {
                return { .success = false, .check = check };
            }
            (commitUpdate(updates), ...);
            return { .success = true, .check = Detail::RangeCheck::ok };
        }

#endif

#ifdef USE_FILE_PERSISTENCE

        /** @brief Serializes the group and its datapoints to a file.
         *  @param path Destination file path.
         *  @return Serialization status.
         */
        [[nodiscard]] SerializationStatus serializeGroup(const std::filesystem::path &path) const
        {
            Serialization value(group.version, group.baseId, path, datapoints);
            return tracePersistence(value.write());
        }

        /** @brief Deserializes a group and its datapoints from a file.
         *  @param path Source file path.
         *  @return Deserialization status.
         */
        [[nodiscard]] SerializationStatus deserializeGroup(const std::filesystem::path &path) const
        {
            Deserialization value(group.version, group.baseId, path, datapoints, group.allowUpgrade);
            return tracePersistence(value.read());
        }

        /** @brief Serializes the group through a caller-owned storage backend.
         *  @tparam Backend Storage backend type satisfying Persistence::StorageBackend.
         *  @param backend Backend to receive serialized bytes.
         *  @return Serialization status.
         */
        template<DataLayer::Persistence::StorageBackend Backend>
        [[nodiscard]] SerializationStatus serializeGroup(Backend &backend) const
        {
            return tracePersistence(DataLayer::Persistence::serialize(backend, group.version, group.baseId, datapoints));
        }

        /** @brief Deserializes the group through a caller-owned storage backend.
         *  @tparam Backend Storage backend type satisfying Persistence::StorageBackend.
         *  @param backend Backend providing serialized bytes.
         *  @return Deserialization status.
         */
        template<DataLayer::Persistence::StorageBackend Backend>
        [[nodiscard]] SerializationStatus deserializeGroup(const Backend &backend) const
        {
            return tracePersistence(DataLayer::Persistence::deserialize(backend, group.version, group.baseId, datapoints, group.allowUpgrade));
        }

#endif

      private:
        template<typename...>
        friend struct Dispatcher;

        template<typename T>
        [[nodiscard]] constexpr Detail::CheckResult setDatapointWithoutTrace(uint32_t dataPointId, const T &value) const
        {
            return std::apply(
              [&](auto &...args) {
                  bool ret = false;
                  auto check{ Detail::RangeCheck::notChecked };

                  ((args.matchesId(dataPointId) && (setter(value, args, ret, check))) || ... || false);

                  return Detail::CheckResult{ .success = ret, .check = check };
              },
              datapoints);
        }

#ifdef USE_TRACE_HOOKS
        constexpr static void traceRejectedWrite(uint32_t dataPointId, const Detail::CheckResult &result)
        {
            if (!result.success && !std::is_constant_evaluated())
            {
                Trace::emit({ .kind = Trace::EventKind::WriteRejected,
                  .source = Trace::Source::Core,
                  .identifier = dataPointId,
                  .detail = static_cast<uint32_t>(result.check),
                  .success = false });
            }
        }
#endif

#ifdef USE_FILE_PERSISTENCE
        constexpr SerializationStatus tracePersistence(SerializationStatus status) const
        {
#ifdef USE_TRACE_HOOKS
            if (!status.result)
            {
                Trace::emit({ .kind = Trace::EventKind::PersistenceError,
                  .source = Trace::Source::Persistence,
                  .identifier = group.baseId,
                  .detail = static_cast<uint32_t>(status.errorCode),
                  .success = false });
            }
#endif
            return status;
        }
#endif

#ifdef USE_TRANSACTIONAL_UPDATES
        constexpr bool validateUpdate(const auto &update, Detail::RangeCheck &check) const
        {
            bool found = false;
            bool valid = false;
            std::apply(
              [&](const auto &...args) {
                  (([&] {
                      if (!found && args.matchesId(update.dataPointId))
                      {
                          found = true;
                          valid = validateValue(update, args, check);
                      }
                  }()),
                    ...);
              },
              datapoints);
            if (!found)
            {
                check = Detail::RangeCheck::notChecked;
            }
            return found && valid;
        }

        constexpr void commitUpdate(const auto &update) const
        {
            std::apply([&](auto &...args) { ((args.matchesId(update.dataPointId) ? commitValue(update, args) : void()), ...); }, datapoints);
        }

        constexpr static bool validateValue(const auto &update, const auto &args, Detail::RangeCheck &check)
        {
            if constexpr (Helper::WriteConcept<std::remove_cvref_t<decltype(args.TypeAccess)>>
                          && std::is_same_v<std::remove_cvref_t<decltype(args())>, std::remove_cvref_t<decltype(update.value)>>)
            {
                const auto value = Detail::checkValue(update.value);
                check = value.has_value() ? Detail::RangeCheck::ok : value.error();
                return value.has_value();
            }
            check = Detail::RangeCheck::notChecked;
            return false;
        }

        constexpr static void commitValue(const auto &update, auto &args)
        {
            if constexpr (Helper::WriteConcept<std::remove_cvref_t<decltype(args.TypeAccess)>>
                          && std::is_same_v<std::remove_cvref_t<decltype(args())>, std::remove_cvref_t<decltype(update.value)>>)
            {
                std::ignore = args.set(update.value);
            }
        }
#endif

        constexpr static bool setter([[maybe_unused]] const auto &value, [[maybe_unused]] auto &args, [[maybe_unused]] bool &ret, [[maybe_unused]] Detail::RangeCheck &check)
        {
            if constexpr (Helper::WriteConcept<std::remove_cvref_t<decltype(args.TypeAccess)>>
                          && (std::is_same_v<std::remove_cvref_t<decltype(args())>, std::remove_cvref_t<decltype(value)>>))
            {
                check = args.set(value);
                ret = true;
            }
            return true;
        }

        constexpr static bool getter([[maybe_unused]] auto &value, [[maybe_unused]] const auto &args, [[maybe_unused]] bool &ret)
        {
            if constexpr (Helper::ReadConcept<std::remove_cvref_t<decltype(args.TypeAccess)>>
                          && std::is_same_v<std::remove_cvref_t<decltype(args())>, std::remove_cvref_t<decltype(value)>>)
            {
                value = args();
                ret = true;
            }
            return true;
        }
    };

    /** @brief Size information for a group datapoint mapping.
     *  @tparam GroupInfo Group metadata type.
     *  @tparam Datapoints Mapped datapoint types.
     */
    template<typename GroupInfo, typename... Datapoints>
    struct DataPointSize<GroupDataPointMapping<GroupInfo, Datapoints...>>
    {
        /** @brief Sum of the mapped datapoint object sizes. */
        static constexpr std::size_t objectBytes = (sizeof(Datapoints) + ... + 0U);
        /** @brief Sum of the mapped datapoint value payload sizes. */
        static constexpr std::size_t payloadBytes = (sizeof(typename Datapoints::ValueType) + ... + 0U);
    };
}// namespace DataLayer
