#pragma once

#include <Tez/Application/IApplication.hxx>

namespace Tez
{

///
/// @brief Client application: renders a spinning cube under a directional
///        light, exercising the Application/ECS/Render stack end to end.
///
class VulkanClientApplication : public IApplication
{
public:
    using IApplication::IApplication;

    void OnCreate() override;

    void OnFrame(Float32 deltaTime) override;
};

} // namespace Tez
