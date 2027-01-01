#pragma once

#include <Tez/Core/StringStorage.hxx>
#include <compare>
#include <format>
#include <string_view>

namespace Tez
{

///
/// @brief Growing ASCII string: one byte is one character.
/// @note Bytes outside ASCII are stored as '?' and a warning is logged. Use String for
///       text in any language. Safe to relocate, so it can be used in components.
/// @warning CStr() and View() point into a chunk. Do not hold them across allocations.
///
class SimpleString
{
public:
    SimpleString() = default;
    SimpleString(std::string_view text) { Append(text); }
    SimpleString(const Char* text) { Append(std::string_view(text)); }

    void Append(std::string_view text);
    void Append(Char character) { Append(std::string_view(&character, 1)); }

    SimpleString& operator+=(std::string_view text)
    {
        Append(text);
        return *this;
    }

    void Reserve(SizeT capacity) { _storage.Reserve(capacity); }
    void Clear() { _storage.Clear(); }

    [[nodiscard]] SizeT Size() const noexcept { return _storage.Size(); }
    [[nodiscard]] SizeT Capacity() const noexcept { return _storage.Capacity(); }
    [[nodiscard]] Bool IsEmpty() const noexcept { return Size() == 0; }

    [[nodiscard]] const Char* CStr() const noexcept { return _storage.CStr(); }
    [[nodiscard]] std::string_view View() const noexcept { return _storage.View(); }
    operator std::string_view() const noexcept { return View(); }

    ///
    /// @brief The character at an index, or '\0' when out of bounds.
    ///
    [[nodiscard]] Char operator[](SizeT index) const noexcept { return index < Size() ? CStr()[index] : '\0'; }

    friend bool operator==(const SimpleString& a, const SimpleString& b) { return a.View() == b.View(); }
    friend bool operator==(const SimpleString& a, std::string_view b) { return a.View() == b; }
    friend bool operator==(const SimpleString& a, const Char* b) { return a.View() == b; }
    friend auto operator<=>(const SimpleString& a, const SimpleString& b) { return a.View() <=> b.View(); }

private:
    detail::StringStorage _storage;
};

} // namespace Tez

template <>
struct std::formatter<Tez::SimpleString> : std::formatter<std::string_view>
{
    auto format(const Tez::SimpleString& text, std::format_context& ctx) const
    { return std::formatter<std::string_view>::format(text.View(), ctx); }
};
