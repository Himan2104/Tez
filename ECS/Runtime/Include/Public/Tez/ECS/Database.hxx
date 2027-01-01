#pragma once

#include <Tez/Core/Assert.hxx>
#include <Tez/Core/Memory.hxx>
#include <Tez/Core/Types.hxx>
#include <Tez/ECS/Types.hxx>
#include <concepts>
#include <memory>
#include <new>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Tez
{

///
/// @brief Type-erased interface over a per-type component storage.
///
class IComponentStorage
{
public:
    virtual ~IComponentStorage() = default;

    ///
    /// @brief Whether the slot for the given entity index is occupied.
    /// @param entityIndex The entity's storage index.
    /// @return true if a live value is stored at that index.
    ///
    virtual Bool Contains(UInt32 entityIndex) const = 0;

    ///
    /// @brief Default-constructs the value at the given entity index.
    /// @param entityIndex The entity's storage index.
    ///
    virtual void AddAt(UInt32 entityIndex) = 0;

    ///
    /// @brief Destroys the value at the given entity index, if present.
    /// @param entityIndex The entity's storage index.
    ///
    virtual void RemoveAt(UInt32 entityIndex) = 0;

    ///
    /// @brief Mutable access to the value at the given entity index.
    /// @param entityIndex The entity's storage index.
    /// @return void* A pointer to the stored value, or nullptr when absent.
    ///
    virtual void* GetMutableAt(UInt32 entityIndex) = 0;

    ///
    /// @brief Const access to the value at the given entity index.
    /// @param entityIndex The entity's storage index.
    /// @return const void* A pointer to the stored value, or nullptr when absent.
    ///
    virtual const void* GetConstAt(UInt32 entityIndex) const = 0;

    ///
    /// @brief The number of entity-index slots currently mapped.
    /// @return UInt32 The highest mapped index plus one.
    ///
    virtual UInt32 SlotCount() const = 0;

    ///
    /// @brief Destroys every live value in this storage and drops the slot table.
    ///
    virtual void DestroyAll() = 0;
};

///
/// @brief Per-type component storage: one chunk-backed slot per entity index.
/// @note Empty slots hold an invalid Handle; occupied slots point into the
///       dedicated MemTagECS chunk. Handles survive chunk resizes.
/// @tparam T A type satisfying IsComponent.
///
template <IsComponent T>
class ComponentStorage : public IComponentStorage
{
public:
    Bool Contains(UInt32 entityIndex) const override
    { return entityIndex < _slots.size() && _slots[entityIndex].IsValid(); }

    void AddAt(UInt32 entityIndex) override { ::new (AcquireSlot(entityIndex)) T(); }

    ///
    /// @brief Constructs the value in place at the given entity index.
    /// @tparam Args Constructor arguments for T.
    /// @param entityIndex The entity's storage index.
    /// @param args Arguments forwarded to T's constructor.
    /// @return T& A reference to the constructed value.
    ///
    template <typename... Args>
    T& AddWithAt(UInt32 entityIndex, Args&&... args)
    {
        T* slot = AcquireSlot(entityIndex);
        ::new (slot) T(std::forward<Args>(args)...);
        return *slot;
    }

    void RemoveAt(UInt32 entityIndex) override
    {
        if (!Contains(entityIndex)) return;
        if constexpr (!std::is_trivially_destructible_v<T>) _slots[entityIndex].Get()->~T();
        _freeSlots.push_back(_slots[entityIndex]);
        _slots[entityIndex] = Handle<T>{};
    }

    void* GetMutableAt(UInt32 entityIndex) override
    { return Contains(entityIndex) ? _slots[entityIndex].Get() : nullptr; }

    const void* GetConstAt(UInt32 entityIndex) const override
    { return Contains(entityIndex) ? _slots[entityIndex].GetConst() : nullptr; }

    UInt32 SlotCount() const override { return static_cast<UInt32>(_slots.size()); }

    ///
    /// @brief Typed mutable access to the value at the given entity index.
    /// @param entityIndex The entity's storage index.
    /// @return T* A pointer to the stored value, or nullptr when absent.
    ///
    T* GetMutable(UInt32 entityIndex) { return static_cast<T*>(GetMutableAt(entityIndex)); }

    void DestroyAll() override
    {
        for (auto& slot : _slots)
        {
            if (!slot.IsValid()) continue;
            if constexpr (!std::is_trivially_destructible_v<T>) slot.Get()->~T();
            _freeSlots.push_back(slot);
        }
        _slots.clear();
    }

private:
    ///
    /// @brief Obtains the uninitialized chunk slot backing the given entity index,
    ///        growing the slot table or the ECS chunk as needed.
    /// @param entityIndex The entity's storage index.
    /// @return T* A pointer to the uninitialized slot memory.
    ///
    T* AcquireSlot(UInt32 entityIndex)
    {
        if (entityIndex >= _slots.size()) _slots.resize(static_cast<SizeT>(entityIndex) + 1);

        if (!_slots[entityIndex].IsValid() && !_freeSlots.empty())
        {
            _slots[entityIndex] = _freeSlots.back();
            _freeSlots.pop_back();
        }
        if (!_slots[entityIndex].IsValid())
        {
            Chunk* chunk = MemoryManager::Instance().GetOrCreateChunk<typename MemTag<T>::Type>();
            if (!chunk) throw std::bad_alloc();
            _slots[entityIndex] = chunk->AllocateHandle<T>(1);
        }

        return _slots[entityIndex].Get();
    }

    std::vector<Handle<T>> _slots;
    std::vector<Handle<T>> _freeSlots;
};

///
/// @brief Owns the entity table and every per-type component storage of a World.
/// @warning Not thread-safe; drive it from a single thread.
///
class Database
{
public:
    Database() = default;

    ~Database();

    Database(const Database&)            = delete;
    Database& operator=(const Database&) = delete;
    Database(Database&&)                 = delete;
    Database& operator=(Database&&)      = delete;

    ///
    /// @brief Creates a new entity.
    /// @return Entity The fresh entity handle.
    ///
    Entity CreateEntity();

    ///
    /// @brief Destroys an entity, releasing every value stored for it.
    /// @note The old handle becomes invalid immediately; the index is recycled
    ///       with a bumped generation.
    /// @param entity The entity to destroy.
    ///
    void DestroyEntity(Entity entity);

    ///
    /// @brief Checks whether an entity handle still identifies a live entity.
    /// @param entity The handle to check.
    /// @return true if the entity is alive.
    ///
    Bool IsEntityValid(Entity entity) const;

    ///
    /// @brief The number of currently live entities.
    /// @return UInt32 The live entity count.
    ///
    UInt32 GetEntityCount() const { return _liveCount; }

    ///
    /// @brief Destroys every live entity. Registered storages are kept for reuse.
    ///
    void ClearEntities();

    ///
    /// @brief Constructs a value on an entity, replacing one that already exists.
    /// @tparam T A type satisfying IsComponent.
    /// @tparam Args Constructor arguments forwarded to T.
    /// @param entity The owning entity.
    /// @param args Arguments forwarded to T's constructor.
    /// @return T& A reference to the stored value.
    /// @warning The reference is resolved against the current ECS chunk; a later
    ///          allocation may grow the chunk and relocate its data. Do not hold it
    ///          across other ECS allocations.
    ///
    template <IsComponent T, typename... Args>
    T& AddComponent(Entity entity, Args&&... args)
    {
        TEZ_HARD_ASSERT(IsEntityValid(entity), "AddComponent was called on an invalid entity.");

        ComponentStorage<T>& storage = GetOrCreateStorage<T>();
        const UInt32 index           = GetEntityIndex(entity);
        storage.RemoveAt(index);
        return storage.AddWithAt(index, std::forward<Args>(args)...);
    }

    ///
    /// @brief Whether the entity carries the given type.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The entity to check.
    /// @return true if the value is present.
    ///
    template <IsComponent T>
    Bool HasComponent(Entity entity) const
    {
        if (!IsEntityValid(entity)) return false;
        if (const ComponentStorage<T>* storage = GetStorage<T>())
            return storage->Contains(GetEntityIndex(entity));
        return false;
    }

    ///
    /// @brief Mutable access to a stored value.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The owning entity.
    /// @return T& A reference to the stored value.
    ///
    template <IsComponent T>
    T& GetComponent(Entity entity)
    {
        TEZ_HARD_ASSERT(IsEntityValid(entity), "GetComponent was called on an invalid entity.");

        ComponentStorage<T>* storage = GetStorage<T>();
        TEZ_HARD_ASSERT(storage != nullptr && storage->Contains(GetEntityIndex(entity)),
                        "GetComponent was called on an entity without the value.");

        return *storage->GetMutable(GetEntityIndex(entity));
    }

    ///
    /// @brief Soft variant of GetComponent.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The entity to query.
    /// @return T* A pointer to the stored value, or nullptr when absent.
    ///
    template <IsComponent T>
    T* TryGetComponent(Entity entity)
    {
        if (!HasComponent<T>(entity)) return nullptr;
        ComponentStorage<T>* storage = GetStorage<T>();
        return storage->GetMutable(GetEntityIndex(entity));
    }

    ///
    /// @brief Removes the value from the entity, if present.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The owning entity.
    ///
    template <IsComponent T>
    void RemoveComponent(Entity entity)
    {
        if (!IsEntityValid(entity)) return;
        if (ComponentStorage<T>* storage = GetStorage<T>())
            storage->RemoveAt(GetEntityIndex(entity));
    }

    ///
    /// @brief Visits every live entity carrying T, in index order.
    /// @tparam T A type satisfying IsComponent.
    /// @tparam Func A callable invoked as (Entity, T&).
    /// @param func The visit callback.
    /// @warning Do not destroy entities or allocate T values from within the
    ///          callback; visited references may be relocated.
    ///
    template <IsComponent T, typename Func>
    void ForEachComponent(Func&& func)
    {
        ComponentStorage<T>* storage = GetStorage<T>();
        if (!storage) return;

        const UInt32 count = storage->SlotCount();
        for (UInt32 i = 0; i < count; ++i)
        {
            if (!storage->Contains(i)) continue;
            func(MakeEntity(i, _records[i].generation), *storage->GetMutable(i));
        }
    }

private:
    ///
    /// @brief Per-entity-index liveness and generation record.
    ///
    struct EntityRecord
    {
        Bool alive        = false;
        UInt32 generation = 1;
    };

    ///
    /// @brief Marks an entity index dead, bumps its generation and recycles it.
    /// @param index The entity's storage index.
    ///
    void RecycleIndex(UInt32 index);

    template <IsComponent T>
    ComponentStorage<T>& GetOrCreateStorage()
    {
        const UInt64 id = TypeID<T>();
        if (auto it = _storages.find(id); it != _storages.end())
            return static_cast<ComponentStorage<T>&>(*it->second);

        auto storage             = std::make_unique<ComponentStorage<T>>();
        ComponentStorage<T>* ptr = storage.get();
        _storages.emplace(id, std::move(storage));
        return *ptr;
    }

    template <IsComponent T>
    ComponentStorage<T>* GetStorage() const
    {
        const auto it = _storages.find(TypeID<T>());
        return it == _storages.end() ? nullptr
                                     : static_cast<ComponentStorage<T>*>(it->second.get());
    }

    std::vector<EntityRecord> _records;
    std::vector<UInt32> _freeIndices;
    std::unordered_map<UInt64, std::unique_ptr<IComponentStorage>> _storages;
    UInt32 _liveCount = 0;
};

} // namespace Tez
