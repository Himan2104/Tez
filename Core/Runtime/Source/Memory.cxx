#include <Tez/Core/Memory.hxx>
#include <algorithm>
#include <cstring>
#include <iterator>
#include <mutex>
#include <new>

#ifdef TEZ_PLATFORM_WINDOWS
    #define WIN32_LEAN_AND_MEAN
    #define NOMINMAX
    #include <windows.h>
#else
    #include <sys/mman.h>
#endif

namespace Tez
{

namespace
{

/// Address space set aside per arena. Costs no memory until committed.
constexpr size_t kReserveSize = size_t{64} << 30;
constexpr size_t kCommitStep  = size_t{1} << 16;

size_t RoundToCommit(size_t size) { return (size + kCommitStep - 1) & ~(kCommitStep - 1); }

uint8_t* ReserveRange()
{
#ifdef TEZ_PLATFORM_WINDOWS
    void* base = VirtualAlloc(nullptr, kReserveSize, MEM_RESERVE, PAGE_NOACCESS);
#else
    void* base = mmap(nullptr, kReserveSize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (base == MAP_FAILED) base = nullptr;
#endif
    if (base == nullptr) throw std::bad_alloc();
    return static_cast<uint8_t*>(base);
}

void CommitRange(uint8_t* base, size_t size)
{
    if (size > kReserveSize) throw std::bad_alloc();
#ifdef TEZ_PLATFORM_WINDOWS
    const bool ok = VirtualAlloc(base, size, MEM_COMMIT, PAGE_READWRITE) != nullptr;
#else
    const bool ok = mprotect(base, size, PROT_READ | PROT_WRITE) == 0;
#endif
    if (!ok) throw std::bad_alloc();
}

void ReleaseRange(uint8_t* base)
{
    if (base == nullptr) return;
#ifdef TEZ_PLATFORM_WINDOWS
    VirtualFree(base, 0, MEM_RELEASE);
#else
    munmap(base, kReserveSize);
#endif
}

} // namespace

Chunk::Chunk(size_t capacity)
    : _capacity(RoundToCommit(capacity))
    , _offset(0)
    , _rawInitialSize(capacity)
#ifdef TEZ_ENABLE_MEMORY_STATS
    , _peakUsage(0)
    , _allocationCount(0)
    , _rawAllocated(0)
#endif
{
    _buffer = ReserveRange();
    CommitRange(_buffer, _capacity);
}

Chunk::~Chunk()
{
    ReleaseRange(_buffer);
    ReleaseRange(_rawBuffer);
}

void Chunk::Resize(size_t newCapacity)
{
    std::unique_lock lock(_bufferMutex);

    if (newCapacity <= _capacity) return;

    newCapacity = RoundToCommit(newCapacity);
    CommitRange(_buffer, newCapacity);
    _capacity = newCapacity;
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
        _rawBuffer   = ReserveRange();
        _rawCapacity = RoundToCommit(_rawInitialSize);
        CommitRange(_rawBuffer, _rawCapacity);
        _rawFreeList.push_back({0, _rawCapacity});
    }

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
            return RawHandle{this, alignedOffset, size};
        }

        GrowRaw(std::max(_rawCapacity * 2, size + alignment));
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

    newCapacity = RoundToCommit(newCapacity);
    CommitRange(_rawBuffer, newCapacity);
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
