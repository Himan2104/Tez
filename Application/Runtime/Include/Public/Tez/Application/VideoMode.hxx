#pragma once

#include <SDL3/SDL.h>
#include <format>

namespace Tez
{

///
/// @brief A video mode: resolution, refresh rate and pixel format for a display.
/// @note This is SDL's own display mode type. Modes handed out by the
///       Application layer (monitors, windows) can be passed straight to the
///       SDL video API and vice versa, with no conversion or casting.
///
using VideoMode = SDL_DisplayMode;

} // namespace Tez

///
/// @brief std::formatter specialisation rendering a VideoMode as
///        "WIDTHxHEIGHT@REFRESH [PIXEL_FORMAT]".
///
template <>
struct std::formatter<Tez::VideoMode> : std::formatter<std::string>
{
    ///
    /// @brief Formats the mode as "WIDTHxHEIGHT@REFRESH [PIXEL_FORMAT]".
    /// @param vm The mode to serialise.
    /// @param ctx The format context to write into.
    /// @return std::format_context::iterator Iterator past the written characters.
    ///
    auto format(const Tez::VideoMode& vm, std::format_context& ctx) const
    {
        return std::format_to(ctx.out(), "{}x{}@{} [{}]", vm.w, vm.h, vm.refresh_rate,
                              SDL_GetPixelFormatName(vm.format));
    }
};
