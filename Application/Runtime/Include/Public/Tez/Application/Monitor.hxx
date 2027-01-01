#pragma once

#include <Tez/Application/VideoMode.hxx>
#include <Tez/Core/Array.hxx>
#include <Tez/Core/Math.hxx>
#include <Tez/Core/Span.hxx>
#include <Tez/Core/Types.hxx>
#include <format>
#include <string>
#include <string_view>

namespace Tez
{

///
/// @brief A physical display attached to the host.
/// @note Name and supported modes are captured when the display is enumerated;
///       the current mode is always read live.
///
class Monitor
{
public:
    Monitor() = delete;

    ///
    /// @brief Wraps an already-resolved monitor implementation.
    /// @param monitorImpl Shared ownership of the display's backing state.
    ///
    Monitor(std::shared_ptr<class MonitorImpl> monitorImpl);

    ///
    /// @brief The video modes the display can present in fullscreen.
    /// @return Span<const VideoMode> Snapshot taken when the display was enumerated.
    ///
    [[nodiscard]] Span<const VideoMode> GetSupportedVideoModes() const;

    ///
    /// @brief The video mode the display is currently presenting in.
    /// @return const VideoMode& A live reference into SDL's display state; an empty
    ///        mode if the display no longer reports one.
    ///
    [[nodiscard]] const VideoMode& GetCurrentVideoMode() const;

    ///
    /// @brief The display's human-readable name.
    /// @return std::string_view Name reported by the OS; empty if unknown.
    ///
    [[nodiscard]] std::string_view GetName() const;

    ///
    /// @brief The display's position in the virtual desktop.
    /// @return Vec2i Top-left corner (x, y) in desktop pixels.
    ///
    [[nodiscard]] Vec2i GetPosition() const;

    ///
    /// @brief The area of the display usable for windows (excludes system areas).
    /// @return Vec4i Left, top, width and height in desktop pixels.
    ///
    [[nodiscard]] Vec4i GetWorkArea() const;

    ///
    /// @brief The display's physical panel size.
    /// @return Vec2i Width and height in millimetres; all zero, not exposed by SDL.
    ///
    [[nodiscard]] Vec2i GetPhysicalSize() const;

    ///
    /// @brief The display's UI content scale.
    /// @return Vec2f Uniform (x == y) scale factor; 1.0 when unscaled or unknown.
    ///
    [[nodiscard]] Vec2f GetContentScale() const;

    ///
    /// @brief All displays currently attached to the host.
    /// @return const DynamicArray<Monitor> One entry per connected monitor.
    ///
    [[nodiscard]] static const DynamicArray<Monitor> GetMonitors();

    ///
    /// @brief The OS-designated primary display.
    /// @return Monitor The primary monitor.
    ///
    [[nodiscard]] static Monitor GetPrimaryMonitor();

private:
    ///
    /// @brief Backing display state.
    ///
    std::shared_ptr<class MonitorImpl> _monitorImpl;
};

} // namespace Tez

///
/// @brief std::formatter specialisation rendering a Monitor as its display name.
///
template <>
struct std::formatter<Tez::Monitor> : std::formatter<std::string>
{
    ///
    /// @brief Formats the monitor as its display name.
    /// @param monitor The monitor to serialise.
    /// @param ctx The format context to write into.
    /// @return std::format_context::iterator Iterator past the written characters.
    ///
    constexpr auto format(const Tez::Monitor& monitor, std::format_context& ctx) const
    { return std::format_to(ctx.out(), "{}", monitor.GetName()); }
};
