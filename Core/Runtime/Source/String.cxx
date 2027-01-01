#include <Tez/Core/Log.hxx>
#include <Tez/Core/SimpleString.hxx>
#include <Tez/Core/String.hxx>
#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace Tez
{

namespace detail
{

StringStorage::StringStorage(const StringStorage& other)
{
    Append(other.View());
}

StringStorage::~StringStorage()
{
    if (_handle.IsValid()) MemoryManager::Instance().FreeRaw(_handle);
}

void StringStorage::Swap(StringStorage& other) noexcept
{
    std::swap(_handle, other._handle);
    std::swap(_size, other._size);
    std::swap(_capacity, other._capacity);
}

void StringStorage::Reserve(SizeT capacity)
{
    if (capacity <= _capacity) return;

    const RawHandle handle = MemoryManager::Instance().AllocateRaw<MemTag<Char>::Type>(capacity + 1, alignof(Char));

    /// Resolve the old text only now: the allocation may have moved the whole arena.
    std::memcpy(handle.Get(), CStr(), _size + 1);
    if (_handle.IsValid()) MemoryManager::Instance().FreeRaw(_handle);

    _handle   = handle;
    _capacity = capacity;
}

void StringStorage::Clear()
{
    _size = 0;
    if (_handle.IsValid()) *_handle.Get() = Byte{0};
}

void StringStorage::Append(std::string_view bytes)
{
    if (bytes.empty()) return;

    const SizeT size = _size + bytes.size();
    std::string copy;
    if (size > _capacity)
    {
        /// Growing frees this string's buffer and may move every chunk allocation, and
        /// the bytes could be in either. Keep them somewhere safe first.
        copy  = bytes;
        bytes = copy;
        Reserve(std::max<SizeT>({size, _capacity * 2, 15}));
    }

    Char* data = reinterpret_cast<Char*>(_handle.Get());
    std::memmove(data + _size, bytes.data(), bytes.size());
    data[size] = '\0';
    _size      = size;
}

} // namespace detail

void SimpleString::Append(std::string_view text)
{
    const auto isAscii = [](Char c) { return static_cast<UInt8>(c) < 0x80; };
    if (std::all_of(text.begin(), text.end(), isAscii))
    {
        _storage.Append(text);
        return;
    }

    std::string ascii(text);
    std::replace_if(ascii.begin(), ascii.end(), [&](Char c) { return !isAscii(c); }, '?');
    _storage.Append(ascii);
    LogSystem::GetInstance().Log("SimpleString: non-ASCII bytes were replaced with '?'. Use String for Unicode text.",
                                 LogType::WARNING);
}

namespace
{

constexpr char32_t kReplacement = 0xFFFD;

///
/// @brief Decodes one code point and advances the offset. Malformed input yields U+FFFD
///        for each maximal ill-formed piece (Unicode 3.9, "best practice").
///
char32_t DecodeUtf8(std::string_view text, SizeT& offset)
{
    const UInt8 lead = static_cast<UInt8>(text[offset++]);
    if (lead < 0x80) return lead;

    int trailing       = 0;
    char32_t codePoint = 0;
    UInt8 low          = 0x80; /// allowed range of the first trailing byte: excludes
    UInt8 high         = 0xBF; /// overlong forms, surrogates and values past U+10FFFF

    if (lead >= 0xC2 && lead <= 0xDF)
    {
        trailing  = 1;
        codePoint = lead & 0x1F;
    }
    else if (lead >= 0xE0 && lead <= 0xEF)
    {
        trailing  = 2;
        codePoint = lead & 0x0F;
        if (lead == 0xE0) low = 0xA0;
        if (lead == 0xED) high = 0x9F;
    }
    else if (lead >= 0xF0 && lead <= 0xF4)
    {
        trailing  = 3;
        codePoint = lead & 0x07;
        if (lead == 0xF0) low = 0x90;
        if (lead == 0xF4) high = 0x8F;
    }
    else
        return kReplacement;

    for (; trailing > 0; --trailing)
    {
        if (offset >= text.size()) return kReplacement;
        const UInt8 byte = static_cast<UInt8>(text[offset]);
        if (byte < low || byte > high) return kReplacement;
        codePoint = (codePoint << 6) | (byte & 0x3F);
        low       = 0x80;
        high      = 0xBF;
        ++offset;
    }
    return codePoint;
}

char32_t DecodeUtf16(std::u16string_view text, SizeT& offset)
{
    const char32_t unit = text[offset++];
    if (unit < 0xD800 || unit > 0xDFFF) return unit;
    if (unit > 0xDBFF || offset >= text.size()) return kReplacement;

    const char32_t next = text[offset];
    if (next < 0xDC00 || next > 0xDFFF) return kReplacement;
    ++offset;
    return 0x10000 + ((unit - 0xD800) << 10) + (next - 0xDC00);
}

void EncodeUtf8(std::string& out, char32_t c)
{
    if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = kReplacement;

    if (c < 0x80)
        out += static_cast<Char>(c);
    else if (c < 0x800)
    {
        out += static_cast<Char>(0xC0 | (c >> 6));
        out += static_cast<Char>(0x80 | (c & 0x3F));
    }
    else if (c < 0x10000)
    {
        out += static_cast<Char>(0xE0 | (c >> 12));
        out += static_cast<Char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<Char>(0x80 | (c & 0x3F));
    }
    else
    {
        out += static_cast<Char>(0xF0 | (c >> 18));
        out += static_cast<Char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<Char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<Char>(0x80 | (c & 0x3F));
    }
}

} // namespace

void String::Append(std::string_view utf8)
{
    std::string valid;
    valid.reserve(utf8.size());
    for (SizeT offset = 0; offset < utf8.size();) EncodeUtf8(valid, DecodeUtf8(utf8, offset));
    _storage.Append(valid);
}

void String::Append(std::u8string_view utf8)
{
    Append(std::string_view(reinterpret_cast<const Char*>(utf8.data()), utf8.size()));
}

void String::Append(std::u16string_view utf16)
{
    std::string utf8;
    utf8.reserve(utf16.size());
    for (SizeT offset = 0; offset < utf16.size();) EncodeUtf8(utf8, DecodeUtf16(utf16, offset));
    _storage.Append(utf8);
}

void String::Append(char32_t codePoint)
{
    std::string utf8;
    EncodeUtf8(utf8, codePoint);
    _storage.Append(utf8);
}

SizeT String::Length() const noexcept
{
    const std::string_view text = View();
    return static_cast<SizeT>(
        std::count_if(text.begin(), text.end(), [](Char c) { return (static_cast<UInt8>(c) & 0xC0) != 0x80; }));
}

char32_t String::Next(SizeT& offset) const noexcept
{
    const std::string_view text = View();
    return offset < text.size() ? DecodeUtf8(text, offset) : U'\0';
}

std::u16string String::ToUtf16() const
{
    const std::string_view text = View();
    std::u16string utf16;
    utf16.reserve(text.size());
    for (SizeT offset = 0; offset < text.size();)
    {
        const char32_t c = DecodeUtf8(text, offset);
        if (c < 0x10000)
            utf16 += static_cast<char16_t>(c);
        else
        {
            utf16 += static_cast<char16_t>(0xD800 + ((c - 0x10000) >> 10));
            utf16 += static_cast<char16_t>(0xDC00 + ((c - 0x10000) & 0x3FF));
        }
    }
    return utf16;
}

} // namespace Tez
