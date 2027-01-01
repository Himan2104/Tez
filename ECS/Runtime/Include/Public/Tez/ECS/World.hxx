#pragma once

#include <Tez/Core/Assert.hxx>
#include <Tez/Core/Types.hxx>
#include <Tez/ECS/Database.hxx>
#include <Tez/ECS/Types.hxx>
#include <concepts>
#include <memory>
#include <utility>
#include <vector>

namespace Tez
{

///
/// @brief Top-level ECS container: owns the EntityManager and the registered systems.
/// @warning Not thread-safe; drive it from a single thread.
///
class World
{
public:
    World() = default;

    ~World() { Shutdown(); }

    World(const World&)            = delete;
    World& operator=(const World&) = delete;
    World(World&&)                 = delete;
    World& operator=(World&&)      = delete;

    ///
    /// @brief The entity manager backing this World.
    /// @return EntityManager& A reference to the EntityManager.
    ///
    Database& GetEntityManager() { return _entityManager; }

    ///
    /// @brief The entity manager backing this World.
    /// @return const EntityManager& A const reference to the EntityManager.
    ///
    const Database& GetEntityManager() const { return _entityManager; }

    ///
    /// @brief Creates a new entity.
    /// @return Entity The fresh entity handle.
    ///
    Entity CreateEntity();

    ///
    /// @brief Destroys an entity and every value stored for it.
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
    UInt32 GetEntityCount() const;

    ///
    /// @brief Destroys every live entity.
    ///
    void ClearEntities();

    ///
    /// @brief Constructs a value on an entity, replacing one that already exists.
    /// @tparam T A type satisfying IsComponent.
    /// @tparam Args Constructor arguments forwarded to T.
    /// @param entity The owning entity.
    /// @param args Arguments forwarded to T's constructor.
    /// @return T& A reference to the stored value.
    ///
    template <IsComponent T, typename... Args>
    T& AddComponent(Entity entity, Args&&... args)
    { return _entityManager.AddComponent<T>(entity, std::forward<Args>(args)...); }

    ///
    /// @brief Whether the entity carries the given type.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The entity to check.
    /// @return true if the value is present.
    ///
    template <IsComponent T>
    Bool HasComponent(Entity entity) const
    { return _entityManager.HasComponent<T>(entity); }

    ///
    /// @brief Mutable access to a stored value.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The owning entity.
    /// @return T& A reference to the stored value.
    ///
    template <IsComponent T>
    T& GetComponent(Entity entity)
    { return _entityManager.GetComponent<T>(entity); }

    ///
    /// @brief Soft variant of GetComponent.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The entity to query.
    /// @return T* A pointer to the stored value, or nullptr when absent.
    ///
    template <IsComponent T>
    T* TryGetComponent(Entity entity)
    { return _entityManager.TryGetComponent<T>(entity); }

    ///
    /// @brief Removes the value from the entity, if present.
    /// @tparam T A type satisfying IsComponent.
    /// @param entity The owning entity.
    ///
    template <IsComponent T>
    void RemoveComponent(Entity entity)
    { _entityManager.RemoveComponent<T>(entity); }

    ///
    /// @brief Visits every live entity carrying T, in index order.
    /// @tparam T A type satisfying IsComponent.
    /// @tparam Func A callable invoked as (Entity, T&).
    /// @param func The visit callback.
    ///
    template <IsComponent T, typename Func>
    void ForEachComponent(Func&& func)
    { _entityManager.ForEachComponent<T>(std::forward<Func>(func)); }

    ///
    /// @brief Registers a system, binds it to this World's EntityManager and calls
    ///        its Init() immediately.
    /// @tparam T A concrete system type derived from ISystem.
    /// @tparam Args Constructor arguments forwarded to T after the EntityManager.
    /// @param args Arguments forwarded to T's constructor.
    /// @return T& A reference to the registered system.
    ///
    template <typename T, typename... Args>
    T& RegisterSystem(Args&&... args)
    {
        static_assert(std::derived_from<T, ISystem>, "System types must derive from Tez::ISystem.");
        TEZ_HARD_ASSERT(!_shutDown, "Cannot register a system on a shut-down World.");

        auto system = std::make_unique<T>(_entityManager, std::forward<Args>(args)...);
        T* ptr      = system.get();
        system->Init();
        _systems.push_back(std::move(system));
        return *ptr;
    }

    ///
    /// @brief Ticks every registered system in registration order.
    /// @param deltaTime The duration of the frame in seconds.
    ///
    void Tick(Float32 deltaTime);

    ///
    /// @brief Kills every registered system and destroys every live entity.
    /// @note Idempotent; subsequent calls are no-ops.
    ///
    void Shutdown();

private:
    ///
    /// @brief Declared before _systems so that systems (which hold a reference into
    ///        the EntityManager) are always destroyed first.
    ///
    Database _entityManager;

    std::vector<std::unique_ptr<ISystem>> _systems;

    Bool _shutDown = false;
};

} // namespace Tez
