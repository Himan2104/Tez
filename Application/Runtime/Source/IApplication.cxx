#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <Tez/Application/IApplication.hxx>
#include <Tez/Core/Log.hxx>
#include <Tez/Render/Systems.hxx>
#include <string>

namespace Tez
{

namespace
{

///
/// @brief Upper bound for a single frame's delta time, in seconds.
/// @note Keeps the simulation from taking a giant step after a stall or pause.
///
constexpr Float32 kMaxDeltaTime = 0.1f;

} // namespace

IApplication::IApplication(const WindowLaunchProperties& launchProperties)
    : _window{std::make_unique<Window>(launchProperties)}
{
}

IApplication::~IApplication()
{
    DestroySurface();
}

void IApplication::DestroySurface()
{
    if (_surface == VK_NULL_HANDLE) return;

    _renderer.EndPresentation();
    SDL_Vulkan_DestroySurface(_renderer.GetInstance(), _surface, nullptr);
    _surface = VK_NULL_HANDLE;
    _renderer.Shutdown();
}

int IApplication::Run()
{
    if (!_renderer.CreateInstance())
    {
        TEZ_LOG_ERROR("Application: failed to create the Vulkan instance.");
        return 1;
    }

    SDL_Window* windowHandle = static_cast<SDL_Window*>(_window->GetNativeHandle());
    if (windowHandle == nullptr ||
        !SDL_Vulkan_CreateSurface(windowHandle, _renderer.GetInstance(), nullptr, &_surface))
    {
        TEZ_LOG_ERROR(std::string("Application: failed to create the Vulkan surface: ") + SDL_GetError());
        return 1;
    }
    _renderer.BindSurface(_surface);

    _windowExtent = _window->GetSize();
    _renderer.SetWindowExtent(_windowExtent);

    if (!_renderer.Initialize())
    {
        TEZ_LOG_ERROR("Application: failed to initialize the renderer.");
        return 1;
    }

    _world.RegisterSystem<Render::TransformSystem>();
    _world.RegisterSystem<Render::SceneBuildSystem>(_renderer);
    _world.RegisterSystem<Render::RenderSystem>(_renderer);

    OnCreate();

    Uint64 previousTicks = SDL_GetTicksNS();
    while (true)
    {
        _window->PumpEvents();
        if (_window->ShouldClose() || _closeRequested) break;

        const Vec2u windowSize = _window->GetSize();
        if (windowSize != _windowExtent)
        {
            _windowExtent = windowSize;
            _renderer.SetWindowExtent(windowSize);
        }

        const Uint64 currentTicks = SDL_GetTicksNS();
        Float32 deltaTime = static_cast<Float32>(static_cast<Float64>(currentTicks - previousTicks) * 1.0e-9);
        previousTicks     = currentTicks;
        deltaTime         = Min(deltaTime, kMaxDeltaTime);

        OnFrame(deltaTime);
        _world.Tick(deltaTime);
    }

    DestroySurface();
    return 0;
}

} // namespace Tez
