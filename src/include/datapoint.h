#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <detail.h>
#include <groupInfo.h>
#include <ranges>
#include <span>
#include <trace.h>
#include <type_traits>

namespace DataLayer
{
    /**
     * @brief Compile-time datapoint definition storing one typed value.
     * @tparam T Stored value type.
     * @tparam group Group metadata associated with this datapoint.
     * @tparam id Datapoint ID offset within @p group.
     * @tparam Access Access tag selecting available read and write operations.
     * @tparam Version Datapoint format version.
     * @tparam Name Compile-time datapoint name.
     * @tparam AllowUpgrade Whether persistence deserialization may attempt migration.
     * @tparam Migration Optional migration function used for incompatible stored payload sizes.
     * @tparam LegacyIds Additional datapoint IDs accepted for runtime lookup.
     */
    template<typename T,
      GroupInfo group,
      uint16_t id,
      typename Access,
      auto Version = Version{ 0, 0, 0 },
      FixedString Name = { "" },
      bool AllowUpgrade = false,
      auto Migration = nullptr,
      uint16_t... LegacyIds>
    class DataPoint
    {
      public:
        /** @brief Stored value type. */
        using ValueType = T;
        /** @brief Function type for datapoint change observers. */
        using ChangeCallback = void (*)(const T &value, void *context) noexcept;

      private:
        struct ChangeObserver
        {
            ChangeCallback callback{};
            void *context{};
        };

      public:
        /** @brief Maximum number of datapoint change observers. */
        static constexpr std::size_t ObserverCapacity{ 4U };

        /** @brief Access tag for this datapoint. */
        constexpr static Access TypeAccess{};

        /** @brief Default construction of the datapoint. */
        consteval DataPoint() = default;

        /** @brief Constructs a datapoint with an initial value.
         *  @param value Initial stored value.
         */
        consteval explicit DataPoint(T value) : m_value(value)
        {}

        /** @brief Compile-time datapoint name. */
        static constexpr std::string_view name{ Name };

        /** @brief Gets the global datapoint ID.
         *  @return The group base ID plus the datapoint ID offset.
         */
        [[nodiscard]] constexpr static uint16_t getId() noexcept
        {
            return group.baseId + id;
        }

        /** @brief Tests whether an ID is current or legacy for this datapoint.
         *  @param dataPointId ID to test.
         *  @return true if @p dataPointId identifies this datapoint.
         */
        [[nodiscard]] constexpr static bool matchesId(uint32_t dataPointId) noexcept
        {
            return dataPointId == getId() || ((dataPointId == group.baseId + LegacyIds) || ...);
        }

        /** @brief Gets the datapoint format version.
         *  @return The configured datapoint version.
         */
        [[nodiscard]] constexpr static auto getVersion() noexcept
        {
            return Version;
        }

        /** @brief Reads the stored value.
         *  @return A copy of the stored value.
         */
        [[nodiscard]] constexpr T operator()() const noexcept
        {
            return m_value;
        }

#ifdef DATALAYER_DEBUG_EXPORT
        /** @brief Returns the address of the stored value for debug builds.
         *  @return Pointer to the stored value.
         *  @note Available only when DATALAYER_DEBUG_EXPORT is defined.
         */
        [[nodiscard]] constexpr const T *debugValueAddress() const noexcept
        {
            return &m_value;
        }
#endif

        /** @brief Assigns a value subject to access-independent range validation.
         *  @param value Value to store.
         *  @return This datapoint.
         */
        constexpr DataPoint &operator=(const T &value)
        {
            setValue(value);
            return *this;
        }

        /** @brief Returns a reference to the stored value for readable datapoints.
         *  @return Reference to the stored value.
         *  @tparam A Access type, defaulting to this datapoint's access.
         */
        template<typename A = Access>
            requires Helper::ReadConcept<A>
        [[nodiscard]] T &get() noexcept
        {
            return m_value;
        }

        /** @brief Returns an array element for readable array datapoints.
         *  @param index Element index.
         *  @return Reference to the selected element.
         *  @tparam A Access type, defaulting to this datapoint's access.
         */
        template<typename A = Access>
            requires Helper::ReadConcept<A> && Detail::IsArray<T>
        [[nodiscard]] constexpr auto &get(size_t index)
        {
            return m_value.at(index);
        }

        /** @brief Serializes the stored value as a byte span.
         *  @return Read-only bytes containing the in-memory representation.
         *  @tparam A Access type, defaulting to this datapoint's access.
         */
        template<typename A = Access>
            requires Helper::ReadConcept<A>
        [[nodiscard]] auto serialize()
        {
            static_assert(std::is_trivially_copyable_v<T>);
            return std::as_bytes(std::span{ &m_value, 1 });
        }

        /** @brief Validates and stores a new value for writable datapoints.
         *  @param value Value to store.
         *  @return Range validation result.
         *  @tparam A Access type, defaulting to this datapoint's access.
         */
        template<typename A = Access>
            requires Helper::WriteConcept<A>
        [[nodiscard]] constexpr auto set(const T &value) noexcept
        {
            return setValue(value);
        }

        /** @brief Validates and stores one array element for writable array datapoints.
         *  @param index Element index.
         *  @param value Element value.
         *  @tparam A Access type, defaulting to this datapoint's access.
         */
        template<typename A = Access>
            requires Helper::WriteConcept<A> && Detail::IsArray<T>
        constexpr void set(size_t index, const auto &value)
        {
            m_value.at(index) = value;
            notifyChange();
        }

        /** @brief Replaces the stored value from exactly sized serialized bytes.
         *  @param bytes Source bytes whose size must equal sizeof(T).
         *  @tparam A Access type, defaulting to this datapoint's access.
         *  @note Change observers are notified only after a successful copy.
         */
        template<typename A = Access>
            requires Helper::WriteConcept<A>
        void deserialize(std::span<const std::byte> bytes)
        {
            if (bytes.size() == sizeof(T))
            {
                std::memcpy(&m_value, bytes.data(), sizeof(T));
                notifyChange();
            }
        }

        /** @brief Returns the compile-time size of an array datapoint.
         *  @return Number of elements.
         *  @tparam Type Array value type, defaulting to T.
         */
        template<typename Type = T>
            requires Detail::IsArray<Type>
        [[nodiscard]] static constexpr auto size() noexcept
        {
            return Type{}.size();
        }

        /** @brief Reports whether persistence upgrade migration is permitted.
         *  @return The configured AllowUpgrade value.
         */
        [[nodiscard]] static constexpr bool getIsUpgradeAllowed() noexcept
        {
            return AllowUpgrade;
        }

        /** @brief Attempts to migrate bytes from a source datapoint version.
         *  @param sourceVersion Stored datapoint version.
         *  @param source Stored payload bytes.
         *  @param destination Destination value to populate.
         *  @return true if migration produced a destination value.
         */
        [[nodiscard]] static bool tryMigrate(const DataLayer::Version &sourceVersion, std::span<const std::byte> source, T &destination) noexcept
        {
            if constexpr (!std::is_same_v<decltype(Migration), std::nullptr_t>)
            {
                static_assert(std::is_trivially_copyable_v<T>);
                return Migration(sourceVersion, source, std::as_writable_bytes(std::span{ &destination, 1 }));
            }
            else
            {
                return false;
            }
        }

        /** @brief Replaces all datapoint observers with one callback.
         *  @param callback Callback to register.
         *  @param context Context passed to the callback.
         */
        constexpr void setChangeCallback(ChangeCallback callback, void *context = nullptr) noexcept
        {
            clearChangeCallbacks();
            std::ignore = addChangeCallback(callback, context);
        }

        /** @brief Removes the datapoint callback previously installed as the single callback. */
        constexpr void clearChangeCallback() noexcept
        {
            clearChangeCallbacks();
        }

        /** @brief Adds a change observer if capacity and duplicate rules allow.
         *  @param callback Callback to register.
         *  @param context Context passed to the callback.
         *  @return false for a null callback or full observer storage; otherwise true.
         */
        [[nodiscard]] constexpr bool addChangeCallback(ChangeCallback callback, void *context = nullptr) noexcept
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
        [[nodiscard]] constexpr bool removeChangeCallback(ChangeCallback callback, void *context = nullptr) noexcept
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

        /** @brief Removes all datapoint change observers. */
        constexpr void clearChangeCallbacks() noexcept
        {
            m_changeCallbacks = {};
        }

      private:
        constexpr auto setValue(const T &value)
        {
            const auto result = Detail::checkValue(value);
            if (result.has_value())
            {
                m_value = *result;
                notifyChange();
                return Detail::RangeCheck::ok;
            }
#ifdef USE_TRACE_HOOKS
            if (!std::is_constant_evaluated())
            {
                Trace::emit({ .kind = Trace::EventKind::RangeRejected,
                  .source = Trace::Source::Core,
                  .identifier = getId(),
                  .detail = static_cast<uint32_t>(result.error()),
                  .success = false });
            }
#endif
            return result.error();
        }

        constexpr void notifyChange() noexcept
        {
            std::ranges::for_each(m_changeCallbacks | std::views::filter([](const ChangeObserver &observer) { return observer.callback != nullptr; }),
              [this](const ChangeObserver &observer) { observer.callback(m_value, observer.context); });
            group.notifyChange(getId());
        }

        T m_value{};
        std::array<ChangeObserver, ObserverCapacity> m_changeCallbacks{};
    };
}// namespace DataLayer
