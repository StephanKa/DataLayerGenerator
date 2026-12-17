#pragma once
#include <array>
#include <concepts>
#include <cstdint>
#include <expected>
#include <helper.h>
#include <string>
#include <string_view>

namespace DataLayer::Detail
{
    /**
     * @brief Creates a fixed array filled with the supplied value.
     * @tparam T Array element type.
     * @tparam N Array size.
     * @param value Value copied into every element.
     * @return The initialized array.
     */
    template<typename T, size_t N>
    [[nodiscard]] constexpr std::array<T, N> make_array(T value) noexcept
    {
        std::array<T, N> temp{};
        temp.fill(value);
        return temp;
    }

    /** @brief Indicates whether a type has a value_type suitable for array datapoint handling. */
    template<typename Type>
    concept IsArray = requires { typename Type::value_type; } && !std::is_same_v<std::decay_t<Type>, std::string>;

    /** @brief Thin constexpr-capable wrapper around a scalar value type. */
    template<typename Type>
    struct BaseType
    {
        /** @brief Constructs a wrapper with the default value. */
        constexpr BaseType() = default;

        /** @brief Constructs a wrapper by converting a value to Type.
         *  @param val Value to convert.
         */
        constexpr BaseType(const auto &val) : value{ static_cast<Type>(val) }
        {}

        /** @brief Reads the stored value.
         *  @return A copy of the stored value.
         */
        constexpr Type operator()() const noexcept
        {
            return value;
        }

        /** @brief Stored value. */
        Type value{};
    };

    /** @brief Identifies the result of datapoint value validation. */
    enum class RangeCheck : std::uint8_t
    {
        /** @brief Numeric value is below the configured minimum. */
        underflow,
        /** @brief Numeric value is above the configured maximum. */
        overflow,
        /** @brief Numeric value does not match the configured step. */
        stepMismatch,
        /** @brief Value is not one of the configured allowed values. */
        notAllowed,
        /** @brief String or array length is below the configured minimum. */
        lengthUnderflow,
        /** @brief String or array length is above the configured maximum. */
        lengthOverflow,
        /** @brief String does not match the configured glob pattern. */
        patternMismatch,
        /** @brief Validation passed. */
        ok,
        /** @brief Validation did not apply or was not performed. */
        notChecked
    };

    /** @brief Result returned by datapoint write dispatch operations. */
    struct CheckResult
    {
        /** @brief true if a matching writable datapoint accepted the write. */
        bool success{ false };
        /** @brief Range or dispatch check outcome. */
        RangeCheck check{ RangeCheck::notChecked };
    };

    /** @brief Requires Minimum and Maximum static members. */
    template<typename Type>
    concept hasRange = requires {
        Type::Minimum;
        Type::Maximum;
    };

    /** @brief Requires a Step static member. */
    template<typename Type>
    concept hasStep = requires { Type::Step; };

    /** @brief Requires an AllowedValues static member. */
    template<typename Type>
    concept hasAllowedValues = requires { Type::AllowedValues; };

    /** @brief Requires a MinimumLength static member. */
    template<typename Type>
    concept hasMinimumLength = requires { Type::MinimumLength; };

    /** @brief Requires a MaximumLength static member. */
    template<typename Type>
    concept hasMaximumLength = requires { Type::MaximumLength; };

    /** @brief Requires a Pattern static member. */
    template<typename Type>
    concept hasPattern = requires { Type::Pattern; };

    /**
     * @brief Matches a string against a glob pattern using ? and * wildcards.
     * @param value String to test.
     * @param pattern Glob pattern.
     * @return true if the string matches the pattern.
     */
    [[nodiscard]] constexpr bool matchesGlob(std::string_view value, std::string_view pattern) noexcept
    {
        size_t valueIndex{};
        size_t patternIndex{};
        size_t wildcardIndex{ std::string_view::npos };
        size_t wildcardValueIndex{};
        while (valueIndex < value.size())
        {
            if (patternIndex < pattern.size() && (pattern[patternIndex] == '?' || pattern[patternIndex] == value[valueIndex]))
            {
                ++valueIndex;
                ++patternIndex;
            }
            else if (patternIndex < pattern.size() && pattern[patternIndex] == '*')
            {
                wildcardIndex = patternIndex++;
                wildcardValueIndex = valueIndex;
            }
            else if (wildcardIndex != std::string_view::npos)
            {
                patternIndex = wildcardIndex + 1U;
                valueIndex = ++wildcardValueIndex;
            }
            else
            {
                return false;
            }
        }
        while (patternIndex < pattern.size() && pattern[patternIndex] == '*')
        {
            ++patternIndex;
        }
        return patternIndex == pattern.size();
    }

    /**
     * @brief Validates a value against range, allowed-value, length, step, or pattern metadata.
     * @tparam T Value or wrapper type to validate.
     * @param value Value to validate.
     * @return The value on success or a RangeCheck error.
     */
    template<typename T>
    [[nodiscard]] constexpr auto checkValue(T value) noexcept
    {
        using Type = std::remove_cvref_t<T>;
        if constexpr (hasRange<Type>)
        {
            using RetType = std::expected<T, RangeCheck>;
            if (value() < Type::Minimum)
            {
                return RetType{ std::unexpected(RangeCheck::underflow) };
            }
            if (value() > Type::Maximum)
            {
                return RetType{ std::unexpected(RangeCheck::overflow) };
            }
            if constexpr (hasStep<Type>)
            {
                if ((value() - Type::Minimum) % Type::Step != 0)
                {
                    return RetType{ std::unexpected(RangeCheck::stepMismatch) };
                }
            }
            if constexpr (hasAllowedValues<Type>)
            {
                for (const auto allowed : Type::AllowedValues)
                {
                    if (value() == allowed)
                    {
                        return RetType{ value };
                    }
                }
                return RetType{ std::unexpected(RangeCheck::notAllowed) };
            }
            else
            {
                return RetType{ value };
            }
        }
        else
        {
            using RetType = std::expected<T, RangeCheck>;
            if constexpr (hasAllowedValues<Type>)
            {
                for (const auto allowed : Type::AllowedValues)
                {
                    if (value() == allowed)
                    {
                        return RetType{ value };
                    }
                }
                return RetType{ std::unexpected(RangeCheck::notAllowed) };
            }
            else
            {
                if constexpr (hasMinimumLength<Type>)
                {
                    if (value().size() < Type::MinimumLength)
                    {
                        return RetType{ std::unexpected(RangeCheck::lengthUnderflow) };
                    }
                }
                if constexpr (hasMaximumLength<Type>)
                {
                    if (value().size() > Type::MaximumLength)
                    {
                        return RetType{ std::unexpected(RangeCheck::lengthOverflow) };
                    }
                }
                if constexpr (hasPattern<Type>)
                {
                    if (!matchesGlob(value(), Type::Pattern))
                    {
                        return RetType{ std::unexpected(RangeCheck::patternMismatch) };
                    }
                }
                return RetType{ value };
            }
        }
    }
}// namespace DataLayer::Detail
