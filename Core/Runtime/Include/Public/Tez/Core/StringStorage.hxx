#pragma once

#include <Tez/Core/Memory.hxx>
#include <Tez/Core/Types.hxx>
#include <string_view>

namespace Tez::detail
{

///
/// @brief Growing, null-terminated byte buffer behind SimpleString and String.
/// @note Holds a handle and never a pointer, including to itself, so the object and its
///       text may both be relocated by a growing chunk. The text lives in the chunk of
///       MemTag<Char>; it must be released before that chunk is reset.
///
class StringStorage
{
public:
    StringStorage() = default;
    StringStorage(const StringStorage& other);
    StringStorage(StringStorage&& other) noexcept { Swap(other); }
    StringStorage& operator=(StringStorage other) noexcept
    {
        Swap(other);
        return *this;
    }
    ~StringStorage();

    void Swap(StringStorage& other) noexcept;
    void Reserve(SizeT capacity);
    void Clear();

    ///
    /// @brief Adds raw bytes. The bytes may come from this string or from any chunk, even
    ///        if storing them makes that chunk grow.
    ///
    void Append(std::string_view bytes);

    [[nodiscard]] SizeT Size() const noexcept { return _size; }
    [[nodiscard]] SizeT Capacity() const noexcept { return _capacity; }
    [[nodiscard]] const Char* CStr() const noexcept
    { return _handle.IsValid() ? reinterpret_cast<const Char*>(_handle.GetConst()) : ""; }
    [[nodiscard]] std::string_view View() const noexcept { return {CStr(), _size}; }

private:
    RawHandle _handle{};
    SizeT _size{0};
    SizeT _capacity{0}; /// characters, not counting the terminator
};

} // namespace Tez::detail
