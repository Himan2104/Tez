#pragma once

#include <Tez/Core/Types.hxx>
#include <string>
#include <vulkan/vulkan.h>

namespace Tez::Render::Vulkan
{

///
/// @brief Options for creating the Vulkan device tier.
///
struct DeviceOptions
{
    ///
    /// @brief Surface to present to, created and owned by the caller (e.g. the
    ///        Application layer); may be VK_NULL_HANDLE for headless use
    ///        (skips present-queue requirements). Surface extensions are
    ///        always enabled on the instance, since the host creates the
    ///        presentation surface against this instance after the fact.
    ///
    VkSurfaceKHR surface{VK_NULL_HANDLE};

    ///
    /// @brief Add the Khronos validation layer when available.
    ///
    Bool enableValidation{true};
};

///
/// @brief Owns the VkInstance, the selected physical device, the logical device
///        and its queues.
/// @note This device never creates or destroys the surface; its lifetime is
///       owned by the caller.
///
class Device
{
public:
    ///
    /// @brief Default constructor for the staged initialization path.
    /// @note Call CreateInstance(), BindSurface() and CreateDevices() in that
    ///       order to use a caller-created presentation surface.
    ///
    Device() = default;

    ///
    /// @brief One-shot constructor: instance, surface binding and device tier.
    /// @param options Surface (may be null for headless) and validation options.
    ///
    explicit Device(const DeviceOptions& options);

    ~Device();

    Device(const Device&)            = delete;
    Device& operator=(const Device&) = delete;

    ///
    /// @brief Creates only the VkInstance, with the surface extensions enabled
    ///        so a presentation surface can be created against it later.
    /// @param options Validation options; the surface field is ignored.
    /// @return true on success.
    ///
    [[nodiscard]] Bool CreateInstance(const DeviceOptions& options);

    ///
    /// @brief Binds the caller-created presentation surface.
    /// @param surface The surface to present to; owned by the caller.
    /// @note Must precede CreateDevices(), since physical device selection
    ///       checks present support against the bound surface.
    ///
    void BindSurface(VkSurfaceKHR surface);

    ///
    /// @brief Selects the physical device and creates the logical device and
    ///        its queues.
    /// @return true on success.
    ///
    [[nodiscard]] Bool CreateDevices();

    ///
    /// @return true when the logical device has been created.
    ///
    [[nodiscard]] Bool HasDevices() const { return _device != VK_NULL_HANDLE; }

    ///
    /// @return VkInstance The owning VkInstance.
    ///
    [[nodiscard]] VkInstance GetInstance() const { return _instance; }

    ///
    /// @return VkPhysicalDevice The selected physical device.
    ///
    [[nodiscard]] VkPhysicalDevice GetPhysicalDevice() const { return _physicalDevice; }

    ///
    /// @return VkDevice The logical device.
    ///
    [[nodiscard]] VkDevice GetLogicalDevice() const { return _device; }

    ///
    /// @return VkQueue The graphics (graphics|compute|transfer) queue.
    ///
    [[nodiscard]] VkQueue GetGraphicsQueue() const { return _graphicsQueue; }

    ///
    /// @return VkQueue The present queue; equals the graphics queue when the same
    ///        family serves both or when running headless.
    ///
    [[nodiscard]] VkQueue GetPresentQueue() const { return _presentQueue; }

    ///
    /// @return true when a surface is bound to this device.
    ///
    [[nodiscard]] Bool HasSurface() const { return _surface != VK_NULL_HANDLE; }

    ///
    /// @return VkSurfaceKHR The bound surface (owned by this device).
    ///
    [[nodiscard]] VkSurfaceKHR GetSurface() const { return _surface; }

    ///
    /// @return UInt32 The queue family index of the graphics queue.
    ///
    [[nodiscard]] UInt32 GetGraphicsQueueFamily() const { return _graphicsFamily; }

    ///
    /// @return UInt32 The queue family index of the present queue.
    ///
    [[nodiscard]] UInt32 GetPresentQueueFamily() const { return _presentFamily; }

    ///
    /// @return std::string The name of the selected device.
    ///
    [[nodiscard]] const std::string& GetDeviceName() const { return _deviceName; }

private:
    VkInstance       _instance{VK_NULL_HANDLE};
    VkSurfaceKHR     _surface{VK_NULL_HANDLE};
    VkPhysicalDevice _physicalDevice{VK_NULL_HANDLE};
    VkDevice         _device{VK_NULL_HANDLE};
    VkQueue          _graphicsQueue{VK_NULL_HANDLE};
    VkQueue          _presentQueue{VK_NULL_HANDLE};
    UInt32           _graphicsFamily{0};
    UInt32           _presentFamily{0};
    std::string      _deviceName;
};

} // namespace Tez::Render::Vulkan
