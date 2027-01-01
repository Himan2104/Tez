#pragma once

#include <Tez/Core/StringStorage.hxx>
#include <compare>
#include <format>
#include <string>
#include <string_view>

namespace Tez
{

///
/// @brief Growing Unicode string. Stored as UTF-8; reads and writes UTF-8 and UTF-16.
/// @note The contents are always valid UTF-8: malformed input becomes U+FFFD, as the
///       Unicode standard recommends. Each Append is checked on its own, so do not split
///       a character over two calls. Safe to relocate, so it can be used in components.
/// @warning CStr() and View() point into a chunk. Do not hold them across allocations.
///
class String
{
public:
    String() = default;
    String(std::string_view utf8) { Append(utf8); }
    String(const Char* utf8) { Append(std::string_view(utf8)); }
    String(std::u8string_view utf8) { Append(utf8); }
    String(const char8_t* utf8) { Append(std::u8string_view(utf8)); }
    explicit String(std::u16string_view utf16) { Append(utf16); }
    explicit String(const char16_t* utf16) { Append(std::u16string_view(utf16)); }

    void Append(std::string_view utf8);
    void Append(const Char* utf8) { Append(std::string_view(utf8)); }
    void Append(std::u8string_view utf8);
    void Append(const char8_t* utf8) { Append(std::u8string_view(utf8)); }
    void Append(std::u16string_view utf16);
    void Append(const char16_t* utf16) { Append(std::u16string_view(utf16)); }
    void Append(const String& other) { _storage.Append(other.View()); }

    ///
    /// @brief Adds one Unicode character.
    ///
    void Append(char32_t codePoint);

    template <typename T>
    String& operator+=(const T& text)
    {
        Append(text);
        return *this;
    }

    void Reserve(SizeT bytes) { _storage.Reserve(bytes); }
    void Clear() { _storage.Clear(); }

    ///
    /// @brief Size in bytes of the UTF-8 text.
    ///
    [[nodiscard]] SizeT Size() const noexcept { return _storage.Size(); }
    [[nodiscard]] SizeT Capacity() const noexcept { return _storage.Capacity(); }
    [[nodiscard]] Bool IsEmpty() const noexcept { return Size() == 0; }

    ///
    /// @brief Number of Unicode code points. Counts through the whole text.
    ///
    [[nodiscard]] SizeT Length() const noexcept;

    ///
    /// @brief Reads the character that starts at a byte offset and moves the offset past it.
    /// @return The code point, or U+0000 at the end of the text.
    ///
    [[nodiscard]] char32_t Next(SizeT& offset) const noexcept;

    ///
    /// @brief The text as UTF-16, for APIs such as Win32.
    ///
    [[nodiscard]] std::u16string ToUtf16() const;

    [[nodiscard]] const Char* CStr() const noexcept { return _storage.CStr(); }
    [[nodiscard]] std::string_view View() const noexcept { return _storage.View(); }
    operator std::string_view() const noexcept { return View(); }

    friend bool operator==(const String& a, const String& b) { return a.View() == b.View(); }
    friend bool operator==(const String& a, std::string_view b) { return a.View() == b; }
    friend bool operator==(const String& a, const Char* b) { return a.View() == b; }
    friend auto operator<=>(const String& a, const String& b) { return a.View() <=> b.View(); }

private:
    detail::StringStorage _storage;
};

} // namespace Tez

template <>
struct std::formatter<Tez::String> : std::formatter<std::string_view>
{
    auto format(const Tez::String& text, std::format_context& ctx) const
    { return std::formatter<std::string_view>::format(text.View(), ctx); }
};
