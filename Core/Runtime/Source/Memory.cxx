#include <Tez/Core/Log.hxx>
#include <Tez/Core/Memory.hxx>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <mutex>

namespace Tez
{

namespace
{

/// Call these with no chunk lock held: a log channel may allocate from the same chunk.

#ifdef TEZ_ALLOW_MEMORY_CHUNK_RESIZE
void WarnGrown(std::string_view name, size_t oldCapacity, size_t newCapacity)
{
    LogSystem::GetInstance().Log(
        std::format("Memory chunk '{}' grew from {} to {} bytes. Raise its "
                    "MemTagRules::initialBlockSize; builds without "
                    "TEZ_ALLOW_MEMORY_CHUNK_RESIZE crash here.",
                    name, oldCapacity, newCapacity),
        LogType::WARNING);
}
#else
/// Not an assert macro: this must stop the application even with asserts disabled.
[[noreturn]] void StopOnGrowth(std::string_view name, size_t capacity)
{
    LogSystem::GetInstance().Log(
        std::format("Memory chunk '{}' is full at {} bytes and may not grow. Raise its "
                    "MemTagRules::initialBlockSize, or define TEZ_ALLOW_MEMORY_CHUNK_RESIZE.",
                    name, capacity),
        LogType::ASSERT);
    std::abort();
}
#endif

} // namespace

Chunk::Chunk(size_t capacity, std::string_view name)
    : _name(name)
    , _capacity(capacity)
    , _offset(0)
    , _rawInitialSize(capacity)
#ifdef TEZ_ENABLE_MEMORY_STATS
    , _peakUsage(0)
    , _allocationCount(0)
    , _rawAllocated(0)
#endif
{ _buffer = new uint8_t[_capacity]; }

Chunk::~Chunk()
{
    delete[] _buffer;
    delete[] _rawBuffer;
}

void Chunk::Resize(size_t newCapacity)
{
    std::unique_lock lock(_bufferMutex);

    if (newCapacity <= _capacity) return;
    const size_t oldCapacity = _capacity;

#ifdef TEZ_ALLOW_MEMORY_CHUNK_RESIZE
    uint8_t* newBuffer  = new uint8_t[newCapacity];
    size_t currentUsage = _offset.load(std::memory_order_relaxed);

    if (_buffer && currentUsage > 0) { std::memcpy(newBuffer, _buffer, currentUsage); }
    delete[] _buffer;

    _buffer   = newBuffer;
    _capacity = newCapacity;

    lock.unlock();
    WarnGrown(_name, oldCapacity, newCapacity);
#else
    lock.unlock();
    StopOnGrowth(_name, oldCapacity);
#endif
}

void Chunk::Reset()
{
    _offset.store(0, std::memory_order_release);
#ifdef TEZ_ENABLE_MEMORY_STATS
    _allocationCount.store(0, std::memory_order_relaxed);
    _rawAllocated.store(0, std::memory_order_relaxed);
#endif
    std::unique_lock lock(_rawMutex);
    _rawFreeList.clear();
    if (_rawBuffer) { _rawFreeList.push_back({0, _rawCapacity}); }
}

#ifdef TEZ_ENABLE_MEMORY_STATS
const ChunkStats& Chunk::GetStats() const
{
    std::shared_lock lock(_bufferMutex);
    _stats.totalCapacity     = _capacity;
    _stats.allocatedBytes    = _offset.load(std::memory_order_relaxed);
    _stats.peakBytes         = _peakUsage.load(std::memory_order_relaxed);
    _stats.allocationCount   = _allocationCount.load(std::memory_order_relaxed);

    std::shared_lock rawLock(_rawMutex);
    _stats.rawCapacity       = _rawCapacity;
    _stats.rawAllocatedBytes = _rawAllocated.load(std::memory_order_relaxed);
    return _stats;
}
#endif

size_t Chunk::AlignForward(size_t currentOffset, size_t alignment) const
{ return (currentOffset + (alignment - 1)) & ~(alignment - 1); }

RawHandle Chunk::AllocateRaw(size_t size, size_t alignment)
{
    std::unique_lock lock(_rawMutex);
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) { alignment = 16; }

    if (!_rawBuffer)
    {
        _rawBuffer   = new uint8_t[_rawInitialSize];
        _rawCapacity = _rawInitialSize;
        _rawFreeList.push_back({0, _rawCapacity});
    }

    [[maybe_unused]] size_t grownFrom = 0;
    while (true)
    {
        for (auto it = _rawFreeList.begin(); it != _rawFreeList.end(); ++it)
        {
            RawSpan span         = *it;
            size_t alignedOffset = AlignForward(span.offset, alignment);
            size_t slack         = alignedOffset - span.offset;
            if (slack + size > span.size) { continue; }

            _rawFreeList.erase(it);
            if (slack > 0) { InsertRawFreeSpan(span.offset, slack); }
            if (span.size > slack + size) { InsertRawFreeSpan(alignedOffset + size, span.size - slack - size); }
#ifdef TEZ_ENABLE_MEMORY_STATS
            _rawAllocated.fetch_add(size, std::memory_order_relaxed);
#endif
#ifdef TEZ_ALLOW_MEMORY_CHUNK_RESIZE
            if (grownFrom != 0)
            {
                const size_t grownTo = _rawCapacity;
                lock.unlock();
                WarnGrown(_name, grownFrom, grownTo);
            }
#endif
            return RawHandle{this, alignedOffset, size};
        }

#ifdef TEZ_ALLOW_MEMORY_CHUNK_RESIZE
        if (grownFrom == 0) grownFrom = _rawCapacity;
        GrowRaw(std::max(_rawCapacity * 2, _rawCapacity + size + alignment));
#else
        const size_t capacity = _rawCapacity;
        lock.unlock();
        StopOnGrowth(_name, capacity);
#endif
    }
}

void Chunk::FreeRaw(RawHandle handle)
{
    if (handle.chunk != this) { return; }
    std::unique_lock lock(_rawMutex);
    if (handle.offset + handle.size > _rawCapacity) { return; }
#ifdef TEZ_ENABLE_MEMORY_STATS
    _rawAllocated.fetch_sub(handle.size, std::memory_order_relaxed);
#endif
    InsertRawFreeSpan(handle.offset, handle.size);
}

void Chunk::GrowRaw(size_t newCapacity)
{
    if (newCapacity <= _rawCapacity) { return; }

    uint8_t* newBuffer = new uint8_t[newCapacity];
    if (_rawBuffer && _rawCapacity > 0) { std::memcpy(newBuffer, _rawBuffer, _rawCapacity); }
    delete[] _rawBuffer;

    _rawBuffer = newBuffer;
    InsertRawFreeSpan(_rawCapacity, newCapacity - _rawCapacity);
    _rawCapacity = newCapacity;
}

void Chunk::InsertRawFreeSpan(size_t offset, size_t size)
{
    auto it = _rawFreeList.begin();
    while (it != _rawFreeList.end() && it->offset <= offset) { ++it; }

    if (it != _rawFreeList.begin())
    {
        auto prev = std::prev(it);
        if (prev->offset + prev->size == offset)
        {
            offset = prev->offset;
            size  += prev->size;
            _rawFreeList.erase(prev);
        }
    }

    if (it != _rawFreeList.end() && offset + size == it->offset)
    {
        size += it->size;
        it = _rawFreeList.erase(it);
    }

    _rawFreeList.insert(it, {offset, size});
}

MemoryManager& MemoryManager::Instance()
{
    static MemoryManager instance;
    return instance;
}
} // namespace Tez
