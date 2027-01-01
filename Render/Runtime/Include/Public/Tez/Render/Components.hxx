#pragma once

#include <Tez/Core/Math.hxx>
#include <Tez/Core/Types.hxx>
#include <Tez/ECS/Types.hxx>
#include <Tez/Render/Types.hxx>

namespace Tez::Render
{

///
/// @brief Per-entity pose. Input is position/rotation/scale; the derived fields are
///        owned by TransformSystem and must not be written by game code.
/// @note Set worldDirty = true whenever position, rotation or scale change.
///
struct Transform : IComponent
{
    Vec3f position{0.0f, 0.0f, 0.0f};
    Quatf rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3f scale{1.0f, 1.0f, 1.0f};

    Mat4f localToWorld{IdentityMat4()};
    Mat3f normalMatrix{IdentityMat3()};
    Bool worldDirty{true};
};

///
/// @brief Geometry reference for a renderable entity.
/// @note firstIndex/indexCount select a submesh range inside the referenced asset.
///
struct Mesh : IComponent
{
    AssetId meshId{kInvalidAssetId};
    UInt32 firstIndex{0};
    UInt32 indexCount{0};
};

///
/// @brief Material reference for a renderable entity.
///
struct Material : IComponent
{
    AssetId materialId{kInvalidAssetId};
};

///
/// @brief Draw-class flags for a renderable entity.
/// @note Exactly one of Opaque/Transparent must be set for the entity to be drawn.
///
struct RenderFlags : IComponent
{
    RenderFlag flags{RenderFlag::Opaque};
};

///
/// @brief Scene camera. The application writes the matrices and position;
///        exactly one live entity should have active = true.
///
struct Camera : IComponent
{
    Mat4f projection{IdentityMat4()};
    Mat4f view{IdentityMat4()};
    Mat4f viewProj{IdentityMat4()};
    Vec3f position{0.0f, 0.0f, 0.0f};
    Bool active{false};
};

///
/// @brief Scene light, collected into the frame's lights uniform buffer.
///
struct Light : IComponent
{
    enum class Type : UInt8
    {
        Directional,
        Point,
        Spot
    };

    Type type{Type::Directional};
    Vec3f position{0.0f, 0.0f, 0.0f};
    Vec3f direction{0.0f, 0.0f, -1.0f};
    Vec4f color{1.0f, 1.0f, 1.0f, 1.0f};
    Float32 intensity{1.0f};
    Float32 range{0.0f};
    Float32 innerAngle{20.0f}; /// spot: inner (full brightness) cone angle, degrees
    Float32 outerAngle{45.0f}; /// spot: outer (falloff end) cone angle, degrees
};

///
/// @brief Frame-scoped slot of the entity inside the sorted instance array.
/// @note Assigned by SceneBuildSystem; consumed by editor/debug tooling only.
///
struct InstanceSlot : IComponent
{
    SlotId slot{kInvalidSlot};
};

} // namespace Tez::Render
