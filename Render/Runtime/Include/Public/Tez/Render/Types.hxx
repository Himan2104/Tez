#pragma once

#include <Tez/Core/Math.hxx>
#include <Tez/Core/Memory.hxx>
#include <Tez/Core/Span.hxx>
#include <Tez/Core/Types.hxx>

namespace Tez::Render
{

///
/// @brief Identifier for an asset entry in the Renderer's asset table.
/// @note Zero is reserved; assets are issued starting at one.
///
using AssetId = UInt32;

///
/// @brief Invalid asset identifier.
///
constexpr AssetId kInvalidAssetId = 0;

///
/// @brief Per-entity slot index inside the frame's sorted instance array.
///
using SlotId = UInt32;

///
/// @brief Invalid slot identifier (entity is not in the current frame).
///
constexpr SlotId kInvalidSlot = 0xFFFFFFFFu;

///
/// @brief Maximum number of lights collected per frame; matches the GLSL uniform bound.
///
constexpr UInt32 kMaxLights = 32;

///
/// @brief The 4x4 identity matrix.
/// @note glm's scalar constructor fills every element; this helper exists because
///       there is no identity factory in the math module.
///
inline Mat4f IdentityMat4()
{
    return Mat4f(1.0f, 0.0f, 0.0f, 0.0f,
                 0.0f, 1.0f, 0.0f, 0.0f,
                 0.0f, 0.0f, 1.0f, 0.0f,
                 0.0f, 0.0f, 0.0f, 1.0f);
}

///
/// @brief The 3x3 identity matrix.
///
inline Mat3f IdentityMat3()
{
    return Mat3f(1.0f, 0.0f, 0.0f,
                 0.0f, 1.0f, 0.0f,
                 0.0f, 0.0f, 1.0f);
}

///
/// @brief Draw-class bitmask for a renderable entity.
///
enum class RenderFlag : UInt32
{
    None         = 0,
    Opaque       = 1u << 0,
    Transparent  = 1u << 1,
    CastShadow   = 1u << 2,
    DoubleSided  = 1u << 3,
    NoDepthWrite = 1u << 4
};

///
/// @brief Bitwise union for RenderFlag values.
///
inline constexpr RenderFlag operator|(RenderFlag a, RenderFlag b)
{ return static_cast<RenderFlag>(static_cast<UInt32>(a) | static_cast<UInt32>(b)); }

///
/// @brief Bitwise intersection for RenderFlag values.
///
inline constexpr RenderFlag operator&(RenderFlag a, RenderFlag b)
{ return static_cast<RenderFlag>(static_cast<UInt32>(a) & static_cast<UInt32>(b)); }

///
/// @brief True when every bit set in b is also set in a.
///
inline constexpr Bool Contains(RenderFlag a, RenderFlag b)
{ return (a & b) == b; }

///
/// @brief Memory tag routing per-frame render scratch into a dedicated chunk.
/// @note The chunk is reclaimed via ResetChunk at the end of every frame.
///
struct MemTagRenderFrame : public IMemoryTag
{
};

///
/// @brief Memory tag routing persistent render asset CPU mirrors into a dedicated chunk.
///
struct MemTagRenderAsset : public IMemoryTag
{
};

///
/// @brief CPU vertex payload for mesh assets (32-byte GPU stride).
/// @note Layout must match the vertex input state and base.slang; pad to 32 bytes.
///
struct Vertex
{
    Vec3f position{0.0f, 0.0f, 0.0f};
    Vec3f normal{0.0f, 0.0f, 1.0f};
    Vec2f uv{0.0f, 0.0f};
};

///
/// @brief CPU payload for a mesh asset upload.
///
struct MeshData
{
    Span<const Vertex> vertices{};
    Span<const UInt32> indices{};
};

///
/// @brief CPU payload for a material asset (phase 1: flat color + draw flags).
///
struct MaterialData
{
    Vec4f      baseColor{1.0f, 1.0f, 1.0f, 1.0f};
    RenderFlag flags{RenderFlag::Opaque};
};

} // namespace Tez::Render
