#include <SDL3/SDL.h>
#include <Tez/Application/IApplication.hxx>
#include <Tez/Render/Components.hxx>
#include <cstdio>

using namespace Tez;

///
/// Boot test for the whole stack: opens a window, draws a few objects for a fixed
/// number of frames, resizes once on the way, and shuts down.
/// @note CTest also fails this test on any Vulkan validation error or engine error
///       in its output (see CMakeLists.txt).
///
namespace
{

constexpr int kFrames      = 90;
constexpr int kResizeFrame = 30;

class BootApplication final : public IApplication
{
public:
    using IApplication::IApplication;

    [[nodiscard]] bool Passed() const { return _passed; }

    void OnCreate() override
    {
        constexpr Render::Vertex vertices[3] = {
            {{-0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
            {{0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
            {{0.0f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.5f, 1.0f}},
        };
        constexpr UInt32 indices[3] = {0, 1, 2};
        const Render::AssetId mesh  = GetRenderer().CreateMesh(
            {Span<const Render::Vertex>(vertices, 3), Span<const UInt32>(indices, 3)});

        const Render::RenderFlag both = Render::RenderFlag::DoubleSided;
        AddObject(mesh, -0.5f, Render::RenderFlag::Opaque | both);
        AddObject(mesh, 0.0f, Render::RenderFlag::Opaque | both);
        AddObject(mesh, 0.5f, Render::RenderFlag::Transparent | both);

        /// Identity matrices: the objects sit directly in clip space.
        Render::Camera& camera = GetWorld().AddComponent<Render::Camera>(GetWorld().CreateEntity());
        camera.active          = true;
        GetWorld().AddComponent<Render::Light>(GetWorld().CreateEntity());
    }

    void OnFrame(Float32) override
    {
        if (++_frame == kResizeFrame)
            SDL_SetWindowSize(static_cast<SDL_Window*>(GetWindow()->GetNativeHandle()), 640, 360);

        if (_frame < kFrames) return;

        const Vec2u drawn  = GetRenderer().GetFrameExtent();
        const Vec2u window = GetWindow()->GetSize();
        _passed            = !GetRenderer().IsDeviceLost() && drawn.x > 0 && drawn == window;
        std::printf("%d frames, drawing at %ux%u, window %ux%u\n", _frame, drawn.x, drawn.y, window.x, window.y);
        OnClose();
    }

private:
    void AddObject(Render::AssetId mesh, float x, Render::RenderFlag flags)
    {
        Render::MaterialData material;
        material.baseColor = Vec4f(0.5f + x, 0.6f, 0.9f, 0.5f);
        material.flags     = flags;

        World& world        = GetWorld();
        const Entity entity = world.CreateEntity();
        world.AddComponent<Render::Transform>(entity).position  = Vec3f(x, 0.0f, 0.5f);
        world.AddComponent<Render::Mesh>(entity).meshId         = mesh;
        world.AddComponent<Render::Material>(entity).materialId = GetRenderer().CreateMaterial(material);
        world.AddComponent<Render::RenderFlags>(entity).flags   = flags;
    }

    int _frame   = 0;
    bool _passed = false;
};

} // namespace

int main()
{
    using Flags = WindowLaunchProperties::WindowLaunchFlags;

    const Monitor monitor = Monitor::GetPrimaryMonitor();
    VideoMode mode        = monitor.GetCurrentVideoMode();
    mode.w                = 800;
    mode.h                = 450;

    BootApplication application({"Tez boot test", mode, Flags::Decorated | Flags::Resizable | Flags::Visible, monitor});
    const int exitCode = application.Run();
    if (exitCode != 0) return exitCode;
    return application.Passed() ? 0 : 1;
}
