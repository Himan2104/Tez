#pragma once

#include <Tez/Core/EventSystem.hxx>
#include <Tez/Core/Types.hxx>

namespace Tez::Render
{

///
/// @brief Fired when the host window's client size changes.
/// @note Phase 1 consumes resize information by polling the surface's current
///       extent; this payload is defined for the EventSystem-driven path once
///       Application emits window events.
///
struct WindowResizedEvent : IEvent
{
    UInt32 width{0};
    UInt32 height{0};
};

///
/// @brief Fired when the logical device (or its queues) is lost and the whole
///        device tier must be recreated. Scene and asset state survives.
///
struct DeviceLostEvent : IEvent
{
};

///
/// @brief Fired after a swapchain has been rebuilt following a resize or device loss.
///
struct SwapchainRecreatedEvent : IEvent
{
    UInt32 width{0};
    UInt32 height{0};
};

} // namespace Tez::Render
