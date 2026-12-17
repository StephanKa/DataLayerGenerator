#pragma once
#include <cstdint>
#include <tuple>
#ifdef USE_FMT
#include <fmt/format.h>
#endif
#include <dataPointGroupMapping.h>
#include <datapoint.h>
#include <detail.h>
#include <groupInfo.h>
#include <helper.h>
#include <trace.h>
#include <type_traits>
#ifdef USE_FILE_PERSISTENCE
#include <serialization.h>
#endif

namespace DataLayer
{
    /**
     * @brief Dispatches runtime datapoint ID reads and writes across group mappings.
     * @tparam GroupInfos Group mapping types managed by the dispatcher.
     */
    template<typename... GroupInfos>
    struct Dispatcher
    {
        /** @brief Tuple type holding references to managed group mappings. */
        using ArgsT = std::tuple<GroupInfos &...>;
        /** @brief References to the managed group mappings. */
        ArgsT groups;

        /** @brief Constructs a dispatcher from group mappings.
         *  @param groupInfos References to group mappings.
         */
        consteval explicit Dispatcher(GroupInfos &...groupInfos) : groups(groupInfos...)
        {}

        /** @brief Prints the structure and datapoint IDs when formatted output support is enabled. */
        void printStructure() const
        {
#ifdef USE_FMT
            fmt::print("Structure:\n");
            std::apply([&](const auto &...args) { ((args.printDatapoints()), ...); }, groups);
#endif
        }

        /** @brief Writes a value through a matching runtime datapoint ID.
         *  @tparam T Value type.
         *  @param dataPointId Current or legacy datapoint ID.
         *  @param value Value to validate and store.
         *  @return Success and range-check information.
         */
        template<typename T>
        [[nodiscard]] constexpr Detail::CheckResult setDatapoint(uint32_t dataPointId, const T &value) const
        {
            const auto result = std::apply(
              [&](auto &...args) {
                  bool ret = false;
                  auto check{ Detail::RangeCheck::notChecked };
                  ((setter(dataPointId, value, args, ret, check)) || ... || false);
                  return Detail::CheckResult{ ret, check };
              },
              groups);
#ifdef USE_TRACE_HOOKS
            if (!result.success && !std::is_constant_evaluated())
            {
                Trace::emit({ .kind = Trace::EventKind::WriteRejected,
                  .source = Trace::Source::Core,
                  .identifier = dataPointId,
                  .detail = static_cast<uint32_t>(result.check),
                  .success = false });
            }
#endif
            return result;
        }

        /** @brief Reads a value through a matching runtime datapoint ID.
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
                  ((getter(dataPointId, value, args, ret)) || ... || false);
                  return ret;
              },
              groups);
        }

      private:
        constexpr static bool setter(const uint32_t dataPointId, const auto &value, [[maybe_unused]] auto &args, [[maybe_unused]] bool &ret, Detail::RangeCheck &check)
        {
            const auto returnCheck = args.setDatapointWithoutTrace(dataPointId, value);
            check = returnCheck.check;
            ret |= returnCheck.success;
            return !ret;
        }

        constexpr static bool getter(const uint32_t dataPointId, auto &value, [[maybe_unused]] const auto &args, [[maybe_unused]] bool &ret)
        {
            ret |= args.getDatapoint(dataPointId, value);
            return !ret;
        }
    };
}// namespace DataLayer
