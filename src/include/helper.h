#pragma once
#include <algorithm>
#include <array>
#include <compare>
#include <span>
#include <string_view>

namespace DataLayer
{
    /** @brief Selects a group persistence strategy. */
    enum class PersistenceType : uint8_t
    {
        /** @brief Persistence is disabled. */
        None,
        /** @brief Persistence is performed cyclically. */
        Cyclic,
        /** @brief Persistence is performed after writes. */
        OnWrite
    };

    /** @brief Major, minor, and build version tuple. */
    struct Version
    {
        /** @brief Constructs a version.
         *  @param Major Major version number.
         *  @param Minor Minor version number.
         *  @param Build Build version number.
         */
        constexpr Version(uint32_t Major, uint32_t Minor, uint32_t Build) : major(Major), minor(Minor), build(Build)
        {}

        /** @brief Constructs a zero version. */
        constexpr Version() = default;

        /** @brief Major version number. */
        uint32_t major{};
        /** @brief Minor version number. */
        uint32_t minor{};
        /** @brief Build version number. */
        uint32_t build{};

        /** @brief Three-way comparison of all version fields.
         *  @return Lexicographical ordering by major, minor, then build.
         */
        constexpr auto operator<=>(const Version &) const = default;
        /** @brief Equality comparison of all version fields.
         *  @return true if all version fields are equal.
         */
        constexpr bool operator==(const Version &) const = default;
    };
}// namespace DataLayer

/**
 * @brief Compile-time fixed-size wrapper for a string literal.
 * @tparam N Character count excluding the null terminator.
 */
template<size_t N>
struct FixedString
{
    /** @brief Storage including the null terminator. */
    std::array<char, N + 1> buf{};

    /** @brief Constructs the wrapper from a string literal.
     *  @param str Null-terminated string literal.
     */
    consteval FixedString(const char (&str)[N + 1])
    {
        std::copy_n(str, N + 1, buf.begin());
    }

    /** @brief Converts the stored text to a string view.
     *  @return A view of the stored characters, excluding the terminator.
     */
    [[nodiscard]] constexpr operator std::string_view() const
    {
        return { buf.data(), N };
    }

    /** @brief Gets the character count.
     *  @return The character count excluding the null terminator.
     */
    [[nodiscard]] static constexpr size_t size() noexcept
    {
        return N;
    }
};

/** @brief Deduction guide for FixedString. */
template<unsigned N>
FixedString(const char (&)[N]) -> FixedString<N - 1>;

namespace Helper
{
    /** @brief Access tag permitting read operations. */
    struct READ_ONLY
    {
    };

    /** @brief Access tag permitting write operations. */
    struct WRITE_ONLY
    {
    };

    /** @brief Access tag permitting both read and write operations. */
    struct READ_WRITE
      : READ_ONLY
      , WRITE_ONLY
    {
    };

    /** @brief Tests whether an access tag permits writes. */
    template<typename Access>
    concept WriteConcept = std::is_same_v<Access, READ_WRITE> || std::is_same_v<Access, WRITE_ONLY>;

    /** @brief Tests whether an access tag permits reads. */
    template<typename Access>
    concept ReadConcept = std::is_same_v<Access, READ_WRITE> || std::is_same_v<Access, READ_ONLY>;

    /** @brief Combines callable types into a single overload set. */
    template<class... Ts>
    struct overloaded : Ts...
    {
        using Ts::operator()...;
    };
}// namespace Helper
