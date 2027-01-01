#pragma once

#include <Tez/Core/Array.hxx>
#include <Tez/Core/Math.hxx>
#include <Tez/Core/Types.hxx>
#include <Tez/ECS/Types.hxx>
#include <Tez/Render/Types.hxx>

namespace Tez::Render
{

///
/// @brief One renderable entity per frame, packed for the GPU.
/// @note The Vulkan instance buffer stores the model matrices contiguously
///       (64-byte stride); this struct is the CPU-side record kept for batching.
///
struct InstanceData
{
    Mat4f      model{IdentityMat4()};
    AssetId    meshId{kInvalidAssetId};
    AssetId    materialId{kInvalidAssetId};
    RenderFlag flags{RenderFlag::None};
};

///
/// @brief CPU record of one instance: GPU data, its submesh range and its owning
///        entity. Kept together so the array can be sorted in place.
///
struct InstanceRecord
{
    InstanceData data{};
    UInt32       firstIndex{0};
    UInt32       indexCount{0}; /// zero = whole mesh asset
    Entity       entity{InvalidEntity};
};

///
/// @brief A run of consecutive instances sharing mesh, material, submesh range and
///        draw class. One DrawBatch maps to one vkCmdDrawIndexed (instanced) call.
///
struct DrawBatch
{
    UInt32  firstInstance{0};
    UInt32  count{0};
    AssetId meshId{kInvalidAssetId};
    AssetId materialId{kInvalidAssetId};
    UInt32  firstIndex{0};
    UInt32  indexCount{0}; /// zero = whole mesh asset
};

///
/// @brief CPU record of a scene light; layout must match the GLSL lights UBO entry (48 B).
/// @note position.w encodes the light kind (0 directional / 1 point / 2 spot).
///       Directional lights store their travel direction in direction.xyz.
///
struct LightData
{
    Vec4f   position{0.0f, 0.0f, 0.0f, 0.0f};
    Vec4f   direction{0.0f, 0.0f, -1.0f, 0.0f};
    Float32 intensity{0.0f};
    Float32 range{0.0f};
    Float32 spotInnerCos{1.0f};
    Float32 spotOuterCos{0.0f};
};

///
/// @brief CPU record of the active camera; layout must match the GLSL camera UBO (96 B).
/// @note The two padding floats align position with GLSL's vec3 16-byte offset rule.
///
struct CameraData
{
    Mat4f   viewProj{IdentityMat4()};
    Vec2f   extent{0.0f, 0.0f};
    Float32 _pad0{0.0f};
    Float32 _pad1{0.0f};
    Vec3f   position{0.0f, 0.0f, 0.0f};
};

///
/// @brief Dense, sorted, frame-scoped snapshot of everything the frame will draw.
/// @note Written by SceneBuildSystem, read by RenderSystem. Element types live in
///       the MemTagRenderFrame chunk, reclaimed at the end of the frame.
///
struct SceneSnapshot
{
    DynamicArray<InstanceRecord> instances;
    DynamicArray<DrawBatch>      batches;
    DynamicArray<LightData>      lights;
    CameraData                   camera{};

    ///
    /// @brief Drops all frame data (counts to zero; storage is reclaimed by the
    ///        frame chunk reset, not here).
    ///
    void Reset()
    {
        instances.Clear();
        batches.Clear();
        lights.Clear();
        camera = CameraData{};
    }
};

} // namespace Tez::Render

///
/// @brief Routes per-frame snapshot payloads into the frame-scoped render chunk.
///
template <>
struct Tez::MemTag<Tez::Render::InstanceRecord>
{
    using Type = Tez::Render::MemTagRenderFrame;
};

template <>
struct Tez::MemTag<Tez::Render::DrawBatch>
{
    using Type = Tez::Render::MemTagRenderFrame;
};

template <>
struct Tez::MemTag<Tez::Render::LightData>
{
    using Type = Tez::Render::MemTagRenderFrame;
};
