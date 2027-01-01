#include <Tez/ECS/Database.hxx>

namespace Tez
{

Entity Database::CreateEntity()
{
    UInt32 index;
    if (!_freeIndices.empty())
    {
        index = _freeIndices.back();
        _freeIndices.pop_back();
    }
    else
    {
        TEZ_HARD_ASSERT(_records.size() < static_cast<SizeT>(Limits<UInt32>::max),
                        "Entity index space is exhausted.");
        index = static_cast<UInt32>(_records.size());
        _records.push_back(EntityRecord{});
    }

    _records[index].alive = true;
    ++_liveCount;
    return MakeEntity(index, _records[index].generation);
}

void Database::DestroyEntity(Entity entity)
{
    TEZ_HARD_ASSERT(IsEntityValid(entity), "DestroyEntity was called on an invalid entity.");

    const UInt32 index = GetEntityIndex(entity);
    RecycleIndex(index);

    for (auto& [id, storage] : _storages) storage->RemoveAt(index);
}

Bool Database::IsEntityValid(Entity entity) const
{
    if (entity == InvalidEntity) return false;

    const UInt32 index = GetEntityIndex(entity);
    if (index >= _records.size()) return false;

    return _records[index].alive && _records[index].generation == GetEntityGeneration(entity);
}

void Database::ClearEntities()
{
    for (UInt32 i = 0; i < _records.size(); ++i)
    {
        if (_records[i].alive) RecycleIndex(i);
    }

    for (auto& [id, storage] : _storages)
    {
        for (UInt32 i = 0; i < _records.size(); ++i) storage->RemoveAt(i);
    }
}

void Database::RecycleIndex(UInt32 index)
{
    EntityRecord& record = _records[index];
    record.alive         = false;
    record.generation    = record.generation == Limits<UInt32>::max ? 1 : record.generation + 1;
    _freeIndices.push_back(index);
    --_liveCount;
}

Database::~Database()
{
    for (auto& [id, storage] : _storages) storage->DestroyAll();
}

} // namespace Tez
