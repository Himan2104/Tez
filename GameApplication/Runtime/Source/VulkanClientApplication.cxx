#include <Tez/VulkanClientApplication.hxx>

#include <Tez/Render/Components.hxx>
#include <Tez/Render/Types.hxx>

namespace Tez
{

namespace
{

///
/// @brief Cube geometry: 24 vertices (per-face normals, 32-byte GPU stride)
///        and 36 indices, wound counter-clockwise from outside.
///
constexpr Render::Vertex kCubeVertices[24] = {
    /// +Z face
    {{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
    {{0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
    {{0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
    {{-0.5f, 0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    /// -Z face
    {{0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f}},
    {{-0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {1.0f, 0.0f}},
    {{-0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {1.0f, 1.0f}},
    {{0.5f, 0.5f, -0.5f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f}},
    /// +X face
    {{0.5f, -0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
    {{0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{0.5f, 0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
    {{0.5f, 0.5f, 0.5f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}},
    /// -X face
    {{-0.5f, -0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f}},
    {{-0.5f, -0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
    {{-0.5f, 0.5f, 0.5f}, {-1.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, 0.5f, -0.5f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f}},
    /// +Y face
    {{0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
    {{-0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
    {{-0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f}},
    {{0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}},
    /// -Y face
    {{-0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f}},
    {{0.5f, -0.5f, -0.5f}, {0.0f, -1.0f, 0.0f}, {1.0f, 0.0f}},
    {{0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}, {1.0f, 1.0f}},
    {{-0.5f, -0.5f, 0.5f}, {0.0f, -1.0f, 0.0f}, {0.0f, 1.0f}},
};

///
/// @brief Cube index buffer: two triangles per face.
///
constexpr UInt32 kCubeIndices[36] = {
    0,  1,  2,  0,  2,  3,  4,  5,  6,  4,  6,  7,  8,  9,  10, 8,  10, 11,
    12, 13, 14, 12, 14, 15, 16, 17, 18, 16, 18, 19, 20, 21, 22, 20, 22, 23,
};

} // namespace

void VulkanClientApplication::OnCreate()
{
    Render::Renderer& renderer = GetRenderer();
    World& world               = GetWorld();

    const Render::MeshData cubeMesh{Span<const Render::Vertex>(kCubeVertices, 24),
                                    Span<const UInt32>(kCubeIndices, 36)};
    const Render::AssetId cubeMeshId = renderer.CreateMesh(cubeMesh);

    Render::MaterialData cubeMaterial;
    cubeMaterial.baseColor       = Vec4f(0.35f, 0.65f, 0.95f, 1.0f);
    const Render::AssetId cubeMaterialId = renderer.CreateMaterial(cubeMaterial);

    const Entity cube                  = world.CreateEntity();
    Render::Transform& transform       = world.AddComponent<Render::Transform>(cube);
    transform.rotation                 = AngleAxis(Radians(30.0f), Vec3f(0.0f, 1.0f, 0.0f)) *
        AngleAxis(Radians(-20.0f), Vec3f(1.0f, 0.0f, 0.0f));
    world.AddComponent<Render::Mesh>(cube).meshId          = cubeMeshId;
    world.AddComponent<Render::Material>(cube).materialId  = cubeMaterialId;
    world.AddComponent<Render::RenderFlags>(cube).flags    = Render::RenderFlag::Opaque;

    const Entity cameraEntity = world.CreateEntity();
    Render::Camera& camera    = world.AddComponent<Render::Camera>(cameraEntity);
    camera.active             = true;
    camera.position           = Vec3f(0.0f, 1.0f, 3.5f);

    UpdateCamera(camera);

    const Entity lightEntity = world.CreateEntity();
    Render::Light& light     = world.AddComponent<Render::Light>(lightEntity);
    light.type              = Render::Light::Type::Directional;
    light.direction         = Normalize(Vec3f(-0.4f, -1.0f, -0.3f));
}

void VulkanClientApplication::UpdateCamera(Render::Camera& camera)
{
    /// Plain float at the glm boundary: Float32 is __float32 on this toolchain.
    const Vec2u extent = GetRenderer().GetFrameExtent();
    const float aspect =
        extent.y > 0 ? static_cast<float>(extent.x) / static_cast<float>(extent.y) : 1.0f;

    Mat4f projection = Perspective(Radians(60.0f), aspect, 0.1f, 100.0f);
    /// Vulkan rasterizes depth into [0, 1]; the glm projection maps it into
    /// [-1, 1], so fold the z row into the w row: z' = 0.5 * (z + w).
    projection[2][2] = 0.5f * (projection[2][2] + projection[2][3]);
    projection[3][2] *= 0.5f;
    /// Vulkan clip space has Y pointing down.
    projection[1][1] *= -1.0f;

    camera.projection = projection;
    camera.view     = LookAt(camera.position, Vec3f(0.0f, 0.0f, 0.0f), Vec3f(0.0f, 1.0f, 0.0f));
    camera.viewProj = projection * camera.view;
}

void VulkanClientApplication::OnFrame(Float32 deltaTime)
{
    const Quatf spin = AngleAxis(1.0f * static_cast<float>(deltaTime), Vec3f(0.0f, 1.0f, 0.0f));
    GetWorld().ForEachComponent<Render::Transform>(
        [spin](Entity, Render::Transform& transform)
        {
            transform.rotation   = spin * transform.rotation;
            transform.worldDirty = true;
        });

    /// The aspect ratio follows the window.
    GetWorld().ForEachComponent<Render::Camera>([this](Entity, Render::Camera& camera)
                                                { UpdateCamera(camera); });
}

} // namespace Tez
