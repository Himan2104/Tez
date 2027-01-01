#pragma once

#include <SDL3/SDL.h>
#include <Tez/Core/Log.hxx>
#include <string>

namespace Tez::detail
{

///
/// @brief Ensures the SDL video subsystem is initialized before any window
///        or display work happens in the Application layer.
/// @note Subsequent calls are no-ops; the subsystem is left running for the
///       lifetime of the process.
///
inline void EnsureSdlVideoInitialized()
{
    if (SDL_WasInit(SDL_INIT_VIDEO)) return;

    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        const std::string error =
            std::string("Application: failed to initialize the SDL video subsystem: ") + SDL_GetError();
        TEZ_LOG_ERROR(error);
    }
}

} // namespace Tez::detail
