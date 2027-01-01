#include <vulkan/vulkan.h>
#include <Tez/Core/Log.hxx>
#include <Tez/Render/Vulkan/Device.hxx>
#include <Tez/Render/Vulkan/Error.hxx>
#include <algorithm>
#include <string>
#include <vector>

namespace Tez::Render::Vulkan
{

namespace
{

constexpr char const* kValidationLayer = "VK_LAYER_KHRONOS_validation";

constexpr char const* kPlatformSurfaceExtensions[] =
{
    "VK_KHR_win32_surface",
    "VK_KHR_xcb_surface",
    "VK_KHR_xlib_surface",
    "VK_KHR_wayland_surface",
    "VK_EXT_metal_surface",
    "VK_KHR_directfb_surface",
};

std::vector<std::string> QueryInstanceExtensions()
{
    UInt32 count = 0;
    TEZ_VK_CHECK(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr));

    std::vector<VkExtensionProperties> properties(count);
    TEZ_VK_CHECK(vkEnumerateInstanceExtensionProperties(nullptr, &count, properties.data()));

    std::vector<std::string> extensions;
    extensions.reserve(count);
    for (const auto& property : properties) extensions.emplace_back(property.extensionName);
    return extensions;
}

Bool HasExtension(const std::vector<std::string>& extensions, const char* name)
{
    return std::find(extensions.begin(), extensions.end(), name) != extensions.end();
}

Bool HasQueueFlag(const VkPhysicalDevice device, VkQueueFlags flags)
{
    UInt32 count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

    for (const auto& family : families)
        if ((family.queueFlags & flags) == flags) return true;
    return false;
}

Bool SupportsPresent(const VkPhysicalDevice device, const VkSurfaceKHR surface, UInt32 family)
{
    VkBool32 supported = VK_FALSE;
    TEZ_VK_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(device, family, surface, &supported));
    return supported == VK_TRUE;
}

Bool SupportsPresentAny(const VkPhysicalDevice device, const VkSurfaceKHR surface)
{
    UInt32 familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);

    for (UInt32 family = 0; family < familyCount; ++family)
        if (SupportsPresent(device, surface, family)) return true;
    return false;
}

} // namespace

Device::Device(const DeviceOptions& options)
{
    CreateInstance(options);
    if (options.surface != VK_NULL_HANDLE) BindSurface(options.surface);
    CreateDevices();
}

Bool Device::CreateInstance(const DeviceOptions& options)
{
    TEZ_HARD_ASSERT(_instance == VK_NULL_HANDLE, "Render::Vulkan::Device::CreateInstance may only be called once.");

    const auto instanceExtensions = QueryInstanceExtensions();

    std::vector<const char*> extensions;
    extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    for (const char* name : kPlatformSurfaceExtensions)
        if (HasExtension(instanceExtensions, name)) extensions.push_back(name);

    std::vector<const char*> layers;
    if (options.enableValidation)
    {
        UInt32 count = 0;
        TEZ_VK_CHECK(vkEnumerateInstanceLayerProperties(&count, nullptr));
        std::vector<VkLayerProperties> layerProperties(count);
        TEZ_VK_CHECK(vkEnumerateInstanceLayerProperties(&count, layerProperties.data()));

        Bool found = false;
        for (const auto& layer : layerProperties)
            if (std::string(layer.layerName) == kValidationLayer) { found = true; break; }

        if (found)
            layers.push_back(kValidationLayer);
        else
            TEZ_LOG_WARNING("Render::Vulkan::Device: validation layer requested but not available.");
    }

    VkApplicationInfo applicationInfo
    {
        VK_STRUCTURE_TYPE_APPLICATION_INFO,
        nullptr,
        "Tez",
        VK_MAKE_VERSION(0, 1, 0),
        "Tez Render",
        VK_MAKE_VERSION(0, 1, 0),
        VK_MAKE_VERSION(1, 3, 0)
    };

    VkInstanceCreateInfo instanceCreateInfo
    {
        VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        nullptr,
        0,
        &applicationInfo,
        static_cast<UInt32>(layers.size()),
        layers.data(),
        static_cast<UInt32>(extensions.size()),
        extensions.data()
    };

    TEZ_VK_CHECK(vkCreateInstance(&instanceCreateInfo, nullptr, &_instance));
    return true;
}

void Device::BindSurface(VkSurfaceKHR surface)
{
    TEZ_HARD_ASSERT(_device == VK_NULL_HANDLE,
                    "Render::Vulkan::Device::BindSurface must precede CreateDevices().");
    _surface = surface;
}

Bool Device::CreateDevices()
{
    TEZ_HARD_ASSERT(_instance != VK_NULL_HANDLE,
                    "Render::Vulkan::Device::CreateDevices requires a created instance.");
    TEZ_HARD_ASSERT(_device == VK_NULL_HANDLE, "Render::Vulkan::Device::CreateDevices may only be called once.");

    UInt32 deviceCount = 0;
    TEZ_VK_CHECK(vkEnumeratePhysicalDevices(_instance, &deviceCount, nullptr));
    TEZ_HARD_ASSERT(deviceCount > 0, "Render::Vulkan::Device: no Vulkan physical devices found.");

    std::vector<VkPhysicalDevice> physicalDevices(deviceCount);
    TEZ_VK_CHECK(vkEnumeratePhysicalDevices(_instance, &deviceCount, physicalDevices.data()));

    VkPhysicalDevice selected = VK_NULL_HANDLE;
    for (VkPhysicalDevice candidate : physicalDevices)
    {
        if (!HasQueueFlag(candidate, VK_QUEUE_GRAPHICS_BIT)) continue;
        if (HasSurface() && !SupportsPresentAny(candidate, _surface)) continue;
        selected = candidate;
        break;
    }
    TEZ_HARD_ASSERT(selected != VK_NULL_HANDLE,
                    "Render::Vulkan::Device: no physical device with a graphics queue found.");
    _physicalDevice = selected;

    UInt32 familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(_physicalDevice, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(_physicalDevice, &familyCount, families.data());

    Bool haveGraphics = false;
    Bool havePresent  = !HasSurface();
    for (UInt32 family = 0; family < familyCount; ++family)
    {
        const Bool isGraphics = (families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
        const Bool isPresent  = HasSurface() && SupportsPresent(_physicalDevice, _surface, family);

        if (!haveGraphics && isGraphics)
        {
            _graphicsFamily = family;
            haveGraphics    = true;
            if (isPresent)
            {
                _presentFamily = family;
                havePresent    = true;
            }
        }
        else if (!havePresent && isPresent)
        {
            _presentFamily = family;
            havePresent    = true;
        }
    }
    TEZ_HARD_ASSERT(haveGraphics, "Render::Vulkan::Device: selected device has no graphics queue family.");
    if (HasSurface())
        TEZ_HARD_ASSERT(havePresent, "Render::Vulkan::Device: selected device has no present-capable queue family.");

    /// Plain float (not Float32): vkGetDeviceQueue priorities are C float*.
    std::vector<float> priorities(1, 1.0f);
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    queueCreateInfos.push_back({VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0,
                                _graphicsFamily, 1, priorities.data()});
    if (HasSurface() && _presentFamily != _graphicsFamily)
        queueCreateInfos.push_back({VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0,
                                    _presentFamily, 1, priorities.data()});

    std::vector<const char*> deviceExtensions;
    if (HasSurface()) deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

    VkDeviceCreateInfo deviceCreateInfo
    {
        VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        nullptr,
        0,
        static_cast<UInt32>(queueCreateInfos.size()),
        queueCreateInfos.data(),
        0,
        nullptr,
        static_cast<UInt32>(deviceExtensions.size()),
        deviceExtensions.data(),
        nullptr
    };

    TEZ_VK_CHECK(vkCreateDevice(_physicalDevice, &deviceCreateInfo, nullptr, &_device));

    vkGetDeviceQueue(_device, _graphicsFamily, 0, &_graphicsQueue);
    if (HasSurface() && _presentFamily != _graphicsFamily)
        vkGetDeviceQueue(_device, _presentFamily, 0, &_presentQueue);
    else
        _presentQueue = _graphicsQueue;

    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(_physicalDevice, &properties);
    _deviceName = properties.deviceName;
    return true;
}

Device::~Device()
{
    if (_device != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(_device);
        vkDestroyDevice(_device, nullptr);
    }
    if (_instance != VK_NULL_HANDLE)
        vkDestroyInstance(_instance, nullptr);
}

} // namespace Tez::Render::Vulkan
