#pragma once

#include <Tez/Core/Assert.hxx>
#include <Tez/Core/Types.hxx>
#include <compare>
#include <format>
#include <string_view>
#include <type_traits>

namespace Tez
{

///
/// @brief Fixed-size string: up to N characters, stored inline, never allocates.
/// @note Trivially copyable, so it is safe in any chunk and in components. Text that
///       does not fit is cut off and a warning is logged.
/// @tparam N Maximum number of characters (bytes), not counting the null terminator.
///
template <SizeT N>
class FixedString
{
    static_assert(N > 0, "FixedString needs room for at least one character.");

public:
    constexpr FixedString() = default;

    ///
    /// @brief From a string literal. A literal that does not fit is a compile error.
    ///
    template <SizeT M>
        requires(M - 1 <= N)
    constexpr FixedString(const Char (&literal)[M])
    { Assign(std::string_view(literal)); }

    constexpr explicit FixedString(std::string_view text) { Assign(text); }

    ///
    /// @brief Replaces the contents.
    /// @return true if all of the text fitted.
    ///
    constexpr Bool Assign(std::string_view text)
    {
        /// Not Clear(): the text may be a view into this string.
        const SizeT count = text.size() < N ? text.size() : N;
        for (SizeT i = 0; i < count; ++i) _data[i] = text[i];
        SetSize(count);
        return Fitted(count == text.size());
    }

    ///
    /// @brief Adds text at the end.
    /// @return true if all of the text fitted.
    ///
    constexpr Bool Append(std::string_view text)
    {
        const SizeT room  = N - _size;
        const SizeT count = text.size() < room ? text.size() : room;
        for (SizeT i = 0; i < count; ++i) _data[_size + i] = text[i];
        SetSize(_size + count);
        return Fitted(count == text.size());
    }

    constexpr Bool Append(Char character) { return Append(std::string_view(&character, 1)); }

    constexpr void Clear() { SetSize(0); }

    [[nodiscard]] constexpr SizeT Size() const noexcept { return _size; }
    [[nodiscard]] constexpr Bool IsEmpty() const noexcept { return _size == 0; }
    [[nodiscard]] static constexpr SizeT Capacity() noexcept { return N; }

    [[nodiscard]] constexpr const Char* CStr() const noexcept { return _data; }
    [[nodiscard]] constexpr std::string_view View() const noexcept { return {_data, _size}; }
    constexpr operator std::string_view() const noexcept { return View(); }

    [[nodiscard]] constexpr Char operator[](SizeT index) const noexcept
    {
        TEZ_SOFT_ASSERT(index < _size, "Index Out of Bounds!", '\0');
        return _data[index];
    }

    constexpr const Char* begin() const noexcept { return _data; }
    constexpr const Char* end() const noexcept { return _data + _size; }

    friend constexpr bool operator==(const FixedString& a, const FixedString& b) { return a.View() == b.View(); }
    friend constexpr bool operator==(const FixedString& a, std::string_view b) { return a.View() == b; }
    friend constexpr bool operator==(const FixedString& a, const Char* b) { return a.View() == b; }
    friend constexpr auto operator<=>(const FixedString& a, const FixedString& b) { return a.View() <=> b.View(); }

private:
    constexpr void SetSize(SizeT size)
    {
        _size       = size;
        _data[size] = '\0';
    }

    static constexpr Bool Fitted(Bool fitted)
    {
        if (!fitted && !std::is_constant_evaluated())
            LogSystem::GetInstance().Log("FixedString: the text was too long and has been cut off.", LogType::WARNING);
        return fitted;
    }

    Char _data[N + 1]{};
    SizeT _size{0};
};

template <SizeT M>
FixedString(const Char (&)[M]) -> FixedString<(M > 1 ? M - 1 : 1)>;

} // namespace Tez

template <Tez::SizeT N>
struct std::formatter<Tez::FixedString<N>> : std::formatter<std::string_view>
{
    auto format(const Tez::FixedString<N>& text, std::format_context& ctx) const
    { return std::formatter<std::string_view>::format(text.View(), ctx); }
};
