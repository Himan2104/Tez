#pragma once

#include <Tez/Application/Monitor.hxx>
#include <Tez/Application/VideoMode.hxx>
#include <Tez/Core/Math.hxx>
#include <Tez/Core/Types.hxx>
#include <memory>
#include <string>

namespace Tez
{

///
/// @brief Everything required to create a window.
///
struct WindowLaunchProperties
{
    ///
    /// @brief Optional window launch modifiers (bit flags).
    /// @note EnableVSync is reserved and not applied by the SDL backend;
    ///       presentation pacing is owned by the render backend.
    ///
    enum class WindowLaunchFlags : UInt8
    {
        None        = 0,
        FullScreen  = 1 << 0,
        Decorated   = 1 << 1,
        Resizable   = 1 << 2,
        Transparent = 1 << 3,
        EnableVSync = 1 << 4,
        Maximized   = 1 << 5,
        Visible     = 1 << 6,
        Focused     = 1 << 7
    };

    ///
    /// @brief Window title text.
    ///
    std::string title;

    ///
    /// @brief Initial video mode; its width and height seed the window size
    ///        (in fullscreen the whole mode is applied to the display).
    ///
    VideoMode videoMode;

    ///
    /// @brief Launch modifiers applied to the window.
    ///
    WindowLaunchFlags launchFlags;

    ///
    /// @brief Display the window is created on.
    ///
    Monitor monitor;
};

///
/// @brief Bitwise union of launch flag values.
///
inline constexpr WindowLaunchProperties::WindowLaunchFlags operator|(
    WindowLaunchProperties::WindowLaunchFlags a,
    WindowLaunchProperties::WindowLaunchFlags b)
{
    return static_cast<WindowLaunchProperties::WindowLaunchFlags>(
        static_cast<UInt8>(a) | static_cast<UInt8>(b));
}

///
/// @brief A top-level host window over the platform (an SDL_Window on the SDL
///        backend).
/// @note The window is created hidden unless the Visible flag is set.
///
class Window
{
public:
    Window() = delete;

    ///
    /// @brief Creates the native window from launch properties.
    /// @param props Title, initial mode, launch flags and target monitor.
    ///
    Window(const WindowLaunchProperties& props);

    ///
    /// @brief Destroys the native window and releases its platform resources.
    ///
    ~Window();

    ///
    /// @brief The window's current client area size in pixels.
    /// @return Vec2u Width and height of the drawable area.
    ///
    [[nodiscard]] const Vec2u GetSize() const;

    ///
    /// @brief The native platform handle backing this window.
    /// @return void* An opaque pointer to the platform window (an SDL_Window*
    ///               on the SDL backend).
    ///
    [[nodiscard]] void* GetNativeHandle() const;

    ///
    /// @brief Pumps all pending host events and drains the event queue.
    /// @note The current phase only tracks termination requests (quit and
    ///        close-requested for this window); other events are discarded.
    ///
    void PumpEvents();

    ///
    /// @brief Whether the host or the user has requested this window to close.
    /// @return true once a quit or close-requested event has been pumped.
    ///
    [[nodiscard]] Bool ShouldClose() const;

private:
    ///
    /// @brief The platform window implementation.
    ///
    std::unique_ptr<class WindowImpl> _windowImpl;
};
} // namespace Tez
