#include <Tez/Application/Bootstrapper.hxx>
#include <Tez/Application/Monitor.hxx>
#include <Tez/Application/Window.hxx>
#include <Tez/VulkanClientApplication.hxx>

using Tez::Bootstrapper;
using Tez::Monitor;
using Tez::VulkanClientApplication;
using Tez::WindowLaunchProperties;

int main()
{
    const Monitor primary = Monitor::GetPrimaryMonitor();

    const WindowLaunchProperties launchProperties{
        "Tez Vulkan Client",
        primary.GetCurrentVideoMode(),
        WindowLaunchProperties::WindowLaunchFlags::Resizable |
            WindowLaunchProperties::WindowLaunchFlags::Visible,
        primary,
    };

    return Bootstrapper::Start<VulkanClientApplication>(launchProperties);
}
