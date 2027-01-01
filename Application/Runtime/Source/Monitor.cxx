#include <SDL3/SDL.h>
#include <Tez/Application/Monitor.hxx>
#include <Tez/Application/SdlInit.hxx>
#include <Tez/Application/VideoMode.hxx>
#include <Tez/Core/Array.hxx>
#include <Tez/Core/Log.hxx>
#include <Tez/Core/Math.hxx>
#include <Tez/Core/Span.hxx>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Tez
{

class MonitorImpl
{
public:
    explicit MonitorImpl(SDL_DisplayID displayId)
        : _displayId{displayId}
    {
        detail::EnsureSdlVideoInitialized();

        if (const char* name = SDL_GetDisplayName(_displayId))
        {
            _name = name;
        }

        int count        = 0;
        SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(_displayId, &count);
        if (modes != nullptr)
        {
            _supportedModes.reserve(static_cast<SizeT>(count));
            for (int i = 0; i < count; i++)
            {
                _supportedModes.push_back(*modes[i]);
            }
            SDL_free(modes);
        }
    }

    Vec2i GetPosition() const
    {
        SDL_Rect bounds{};
        if (SDL_GetDisplayBounds(_displayId, &bounds)) return {bounds.x, bounds.y};
        return {};
    }

    Vec4i GetWorkArea() const
    {
        SDL_Rect area{};
        if (SDL_GetDisplayUsableBounds(_displayId, &area)) return {area.x, area.y, area.w, area.h};
        return {};
    }

    Vec2i GetPhysicalSize() const
    {
        return {};
    }

    Vec2f GetContentScale() const
    {
        const float scale = SDL_GetDisplayContentScale(_displayId);
        const float value = scale > 0.0f ? scale : 1.0f;
        return {value, value};
    }

    std::string_view GetName() const { return _name; }

    ///
    /// @brief SDL's live current mode for this display, no copy involved.
    ///
    const VideoMode& GetCurrentVideoMode() const
    {
        if (const VideoMode* mode = SDL_GetCurrentDisplayMode(_displayId))
        {
            return *mode;
        }
        TEZ_LOG_WARNING("Monitor: current video mode unavailable (display disconnected?).");
        return _emptyMode;
    }

    Span<const VideoMode> GetSupportedVideoModes() const
    {
        return Span<const VideoMode>(_supportedModes.data(), _supportedModes.size());
    }

private:
    SDL_DisplayID _displayId{0};
    std::string   _name;
    VideoMode     _emptyMode{};
    std::vector<VideoMode> _supportedModes;
};

Monitor::Monitor(std::shared_ptr<MonitorImpl> monitorImpl)
    : _monitorImpl{std::move(monitorImpl)}
{
}

Span<const VideoMode> Monitor::GetSupportedVideoModes() const
{ return _monitorImpl->GetSupportedVideoModes(); }

const VideoMode& Monitor::GetCurrentVideoMode() const { return _monitorImpl->GetCurrentVideoMode(); }

std::string_view Monitor::GetName() const { return _monitorImpl->GetName(); }

Vec2i Monitor::GetPosition() const { return _monitorImpl->GetPosition(); }

Vec4i Monitor::GetWorkArea() const { return _monitorImpl->GetWorkArea(); }

Vec2i Monitor::GetPhysicalSize() const { return _monitorImpl->GetPhysicalSize(); }

Vec2f Monitor::GetContentScale() const { return _monitorImpl->GetContentScale(); }

const DynamicArray<Monitor> Monitor::GetMonitors()
{
    detail::EnsureSdlVideoInitialized();

    int count          = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);

    DynamicArray<Monitor> monitors;
    if (displays != nullptr)
    {
        monitors.Reserve(static_cast<SizeT>(count));
        for (int i = 0; i < count; i++)
        {
            monitors.EmplaceBack(Monitor(std::make_shared<MonitorImpl>(displays[i])));
        }
        SDL_free(displays);
    }
    return monitors;
}

Monitor Monitor::GetPrimaryMonitor()
{
    detail::EnsureSdlVideoInitialized();
    return Monitor(std::make_shared<MonitorImpl>(SDL_GetPrimaryDisplay()));
}

} // namespace Tez
