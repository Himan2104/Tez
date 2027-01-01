#pragma once

#include <Tez/Core/Memory.hxx>
#include <Tez/Core/Types.hxx>
#include <concepts>

namespace Tez
{

class Database;

///
/// @brief Unique handle identifying an entity instance within a World.
/// @note Packed layout: upper 32 bits hold the generation, lower 32 bits the index.
///
using Entity = UInt64;

///
/// @brief Null entity value. No live entity can ever hold this identity.
///
constexpr Entity InvalidEntity = 0;

///
/// @brief Packs a storage index and a generation into an Entity handle.
/// @param index The entity's storage index.
/// @param generation The entity's generation counter.
/// @return Entity The packed entity handle.
///
inline constexpr Entity MakeEntity(UInt32 index, UInt32 generation)
{ return (static_cast<Entity>(generation) << 32) | static_cast<Entity>(index); }

///
/// @brief Extracts the storage index from an Entity handle.
///
inline constexpr UInt32 GetEntityIndex(Entity entity)
{ return static_cast<UInt32>(entity & 0xFFFFFFFFu); }

///
/// @brief Extracts the generation from an Entity handle.
///
inline constexpr UInt32 GetEntityGeneration(Entity entity)
{ return static_cast<UInt32>(entity >> 32); }

///
/// @brief Memory tag routing ECS allocations to a dedicated raw arena.
///
struct MemTagECS : public IMemoryTag
{
};

///
/// @brief Marker base for all component types.
///
struct IComponent
{
};

///
/// @brief Marker base for tag types (presence-only components).
///
struct ITag
{
};

///
/// @brief Concept satisfied by every type usable as ECS component or tag storage.
///
template <typename T>
concept IsComponent = std::derived_from<T, IComponent> || std::derived_from<T, ITag>;

///
/// @brief Routes component and tag payloads into the dedicated ECS memory chunk.
///
template <IsComponent T>
struct MemTag<T>
{
    using Type = MemTagECS;
};

///
/// @brief Abstract system interface, driven by the World it is registered with.
///
class ISystem
{
public:
    ///
    /// @brief Binds the system to the entity manager of its owning World.
    /// @param entityManager The EntityManager the system operates on.
    ///
    explicit ISystem(Database& entityManager)
        : _entityManager(entityManager)
    {
    }

    virtual ~ISystem() = default;

    ISystem(const ISystem&)            = delete;
    ISystem& operator=(const ISystem&) = delete;

    ///
    /// @brief The EntityManager this system operates on.
    /// @return EntityManager& A reference to the bound EntityManager.
    ///
    Database& GetEntityManager() const { return _entityManager; }

    ///
    /// @brief Called once by the World when the system is registered.
    ///
    virtual void Init() = 0;

    ///
    /// @brief Called by the World once per frame, in registration order.
    /// @param deltaTime The duration of the frame in seconds.
    ///
    virtual void Tick(Float32 deltaTime) = 0;

    ///
    /// @brief Called once by the World during shutdown.
    ///
    virtual void Kill() = 0;

private:
    Database& _entityManager;
};

///
/// @brief Convenience base for user-defined systems.
/// @note Derive from System<T> where T is the concrete system type.
/// @tparam T The concrete system type.
///
template <typename T>
class System : public ISystem
{
public:
    ///
    /// @brief Forwards the EntityManager binding to ISystem.
    /// @param entityManager The EntityManager the system operates on.
    ///
    explicit System(Database& entityManager)
        : ISystem(entityManager)
    {
    }
};

} // namespace Tez
