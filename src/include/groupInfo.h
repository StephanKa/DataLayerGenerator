#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <helper.h>
#include <ranges>
#include <string_view>

namespace DataLayer
{
    /**
     * @brief Compile-time metadata and change observer registry for a group.
     * @tparam BaseId Base ID used to form group-relative datapoint IDs.
     * @tparam Name Compile-time group name.
     * @tparam AllowUpgrade Whether group persistence permits datapoint upgrades.
     * @tparam persistence Selected persistence strategy.
     * @tparam Version Group format version.
     */
    template<uint16_t BaseId, FixedString Name, bool AllowUpgrade, PersistenceType persistence = PersistenceType::None, auto Version = Version{ 0, 0, 0 }>
    struct GroupInfo
    {
        /** @brief Function type for group change observers. */
        using ChangeCallback = void (*)(uint32_t dataPointId, void *context) noexcept;

      private:
        struct ChangeObserver
        {
            ChangeCallback callback{};
            void *context{};
        };

      public:
        /** @brief Maximum number of group change observers. */
        static constexpr std::size_t ObserverCapacity{ 4U };
        /** @brief Configured persistence strategy. */
        constexpr static PersistenceType persist{ persistence };
        /** @brief Base datapoint ID for the group. */
        constexpr static uint16_t baseId{ BaseId };
        /** @brief Configured group format version. */
        constexpr static auto version{ Version };
        /** @brief Compile-time group name. */
        constexpr static std::string_view name{ Name };
        /** @brief Whether persistence upgrades are allowed for the group. */
        constexpr static bool allowUpgrade{ AllowUpgrade };

        /** @brief Adds a group change observer if capacity and duplicate rules allow.
         *  @param callback Callback receiving the changed datapoint ID.
         *  @param context Context passed to the callback.
         *  @return false for a null callback or full observer storage; otherwise true.
         */
        [[nodiscard]] static constexpr bool addChangeCallback(ChangeCallback callback, void *context = nullptr) noexcept
        {
            if (callback == nullptr)
            {
                return false;
            }

            const auto existingObserver =
              std::ranges::find_if(m_changeCallbacks, [callback, context](const ChangeObserver &observer) { return observer.callback == callback && observer.context == context; });
            if (existingObserver != m_changeCallbacks.end())
            {
                return true;
            }

            const auto availableObserver = std::ranges::find_if(m_changeCallbacks, [](const ChangeObserver &observer) { return observer.callback == nullptr; });
            if (availableObserver == m_changeCallbacks.end())
            {
                return false;
            }
            *availableObserver = ChangeObserver{ .callback = callback, .context = context };
            return true;
        }

        /** @brief Removes a matching callback/context pair.
         *  @param callback Callback to remove.
         *  @param context Context associated with the callback.
         *  @return true if a matching observer was removed.
         */
        [[nodiscard]] static constexpr bool removeChangeCallback(ChangeCallback callback, void *context = nullptr) noexcept
        {
            const auto observer = std::ranges::find_if(
              m_changeCallbacks, [callback, context](const ChangeObserver &candidate) { return candidate.callback == callback && candidate.context == context; });
            if (observer == m_changeCallbacks.end())
            {
                return false;
            }
            *observer = {};
            return true;
        }

        /** @brief Removes all group change observers. */
        static constexpr void clearChangeCallbacks() noexcept
        {
            m_changeCallbacks = {};
        }

        /** @brief Gets the size of fixed group observer storage.
         *  @return The storage size in bytes.
         */
        [[nodiscard]] static constexpr std::size_t observerStorageBytes() noexcept
        {
            return sizeof(m_changeCallbacks);
        }

        /** @brief Invokes all registered group change observers.
         *  @param dataPointId ID of the datapoint that changed.
         */
        static constexpr void notifyChange(uint32_t dataPointId) noexcept
        {
            std::ranges::for_each(m_changeCallbacks | std::views::filter([](const ChangeObserver &observer) { return observer.callback != nullptr; }),
              [dataPointId](const ChangeObserver &observer) { observer.callback(dataPointId, observer.context); });
        }

      private:
        inline static std::array<ChangeObserver, ObserverCapacity> m_changeCallbacks{};
    };
}// namespace DataLayer
