#include <SDL3/SDL.h>
#include <Tez/Application/Window.hxx>
#include <Tez/Application/SdlInit.hxx>
#include <Tez/Core/Log.hxx>
#include <string>

namespace Tez
{

namespace
{

///
/// @brief Tests whether a single flag is set in a launch-flags bundle.
///
constexpr Bool HasFlag(const WindowLaunchProperties::WindowLaunchFlags flags,
                       const WindowLaunchProperties::WindowLaunchFlags flag)
{
    return (static_cast<UInt8>(flags) & static_cast<UInt8>(flag)) != 0;
}

} // namespace

class WindowImpl
{
public:
    WindowImpl(const WindowLaunchProperties& props)
    {
        detail::EnsureSdlVideoInitialized();

        SDL_PropertiesID windowProps = SDL_CreateProperties();

        SDL_SetStringProperty(windowProps, SDL_PROP_WINDOW_CREATE_TITLE_STRING, props.title.c_str());

        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_VULKAN_BOOLEAN, true);

        if (props.videoMode.w > 0 && props.videoMode.h > 0)
        {
            SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, props.videoMode.w);
            SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, props.videoMode.h);
        }

        const Vec2i monitorPosition = props.monitor.GetPosition();
        SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_X_NUMBER, monitorPosition.x);
        SDL_SetNumberProperty(windowProps, SDL_PROP_WINDOW_CREATE_Y_NUMBER, monitorPosition.y);

        const auto flags = props.launchFlags;
        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN,
                               !HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::Decorated));
        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN,
                               HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::Resizable));
        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN,
                               HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::FullScreen));
        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_MAXIMIZED_BOOLEAN,
                               HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::Maximized));
        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_TRANSPARENT_BOOLEAN,
                               HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::Transparent));
        SDL_SetBooleanProperty(windowProps, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN,
                               !HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::Visible));

        _window = SDL_CreateWindowWithProperties(windowProps);
        SDL_DestroyProperties(windowProps);

        if (_window == nullptr)
        {
            const std::string error =
                std::string("Application: failed to create window '") + props.title + "': " + SDL_GetError();
            TEZ_LOG_ERROR(error);
            return;
        }

        _windowId = SDL_GetWindowID(_window);

        if (HasFlag(flags, WindowLaunchProperties::WindowLaunchFlags::Focused))
        {
            SDL_RaiseWindow(_window);
        }
    }

    ~WindowImpl()
    {
        if (_window != nullptr) SDL_DestroyWindow(_window);
    }

    void SetVideoMode(const VideoMode& videoMode)
    {
        if (_window == nullptr || videoMode.w <= 0 || videoMode.h <= 0) return;

        if (SDL_GetWindowFlags(_window) & SDL_WINDOW_FULLSCREEN)
        {
            SDL_SetWindowFullscreenMode(_window, &videoMode);
        }
        else
        {
            SDL_SetWindowSize(_window, videoMode.w, videoMode.h);
        }
    }

    Vec2u GetSize() const
    {
        Int32 width  = 0;
        Int32 height = 0;
        if (_window != nullptr) SDL_GetWindowSizeInPixels(_window, &width, &height);
        return {static_cast<UInt32>(width), static_cast<UInt32>(height)};
    }

    void* GetNativeHandle() const { return static_cast<void*>(_window); }

    void PumpEvents()
    {
        if (_window == nullptr) return;

        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            switch (event.type)
            {
                case SDL_EVENT_QUIT:
                    _closeRequested = true;
                    break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    if (event.window.windowID == _windowId) _closeRequested = true;
                    break;
                default:
                    break;
            }
        }
    }

    Bool ShouldClose() const { return _closeRequested; }

private:
    SDL_Window* _window{nullptr};
    SDL_WindowID _windowId{0};
    Bool _closeRequested{false};
};

Window::Window(const WindowLaunchProperties& props)
    : _windowImpl{std::make_unique<WindowImpl>(props)}
{
}

Window::~Window()
{
    _windowImpl.reset();
}

const Vec2u Window::GetSize() const { return _windowImpl->GetSize(); }

void* Window::GetNativeHandle() const { return _windowImpl->GetNativeHandle(); }

void Window::PumpEvents() { _windowImpl->PumpEvents(); }

Bool Window::ShouldClose() const { return _windowImpl->ShouldClose(); }

} // namespace Tez
