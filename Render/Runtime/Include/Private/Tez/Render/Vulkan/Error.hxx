#pragma once

#include <Tez/Core/Assert.hxx>
#include <Tez/Core/Log.hxx>
#include <vulkan/vulkan.h>
#include <format>

namespace Tez::Render::Vulkan
{

///
/// @brief Human-readable name for a Vulkan result code.
/// @param result The VkResult to describe.
/// @return const char* A stable, printable description.
///
[[nodiscard]] const char* ToString(VkResult result);

} // namespace Tez::Render::Vulkan

///
/// @brief Evaluates a Vulkan call and hard-asserts (with a logged message) on failure.
/// @param stmt A Vulkan call returning a VkResult, expected to be VK_SUCCESS.
/// @note Calls with legitimate special results (e.g. vkAcquireNextImage) are handled
///       at the call site, not through this macro.
///
#define TEZ_VK_CHECK(stmt)                                                                     \
    do                                                                                        \
    {                                                                                         \
        VkResult _tezVkResult = (stmt);                                                      \
        TEZ_HARD_ASSERT(_tezVkResult == VK_SUCCESS,                                          \
                        std::format("Vulkan call '{}' failed with {}", #stmt,                 \
                                    Tez::Render::Vulkan::ToString(_tezVkResult))              \
                            .c_str());                                                        \
    } while (0)
