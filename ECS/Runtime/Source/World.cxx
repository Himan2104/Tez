#include <Tez/ECS/World.hxx>

namespace Tez
{

Entity World::CreateEntity()
{ return _entityManager.CreateEntity(); }

void World::DestroyEntity(Entity entity)
{ _entityManager.DestroyEntity(entity); }

Bool World::IsEntityValid(Entity entity) const
{ return _entityManager.IsEntityValid(entity); }

UInt32 World::GetEntityCount() const
{ return _entityManager.GetEntityCount(); }

void World::ClearEntities()
{ _entityManager.ClearEntities(); }

void World::Tick(Float32 deltaTime)
{
    TEZ_HARD_ASSERT(!_shutDown, "Cannot tick a shut-down World.");

    for (auto& system : _systems)
        system->Tick(deltaTime);
}

void World::Shutdown()
{
    if (_shutDown) return;
    _shutDown = true;

    for (auto& system : _systems)
        system->Kill();

    _entityManager.ClearEntities();
}

} // namespace Tez
