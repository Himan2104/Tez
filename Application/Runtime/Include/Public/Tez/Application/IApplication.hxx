#pragma once

#include <Tez/Application/Window.hxx>
#include <Tez/ECS/World.hxx>
#include <Tez/Render/Renderer.hxx>
#include <memory>

namespace Tez
{

///
/// @brief Base class for a Tez application. Merges the Application layer
///        (window, host events) with the Render layer (Vulkan device tier and
///        ECS-driven frame pipeline) into a single engine base.
/// @note Subclasses spawn their scene in OnCreate() and run per-frame logic in
///       OnFrame(); Run() owns everything else (staged renderer initialization,
///       the standard render systems and the main loop).
///
class IApplication
{
public:
    ///
    /// @brief Creates the primary window for the application.
    /// @param launchProperties Title, mode, launch flags and target monitor.
    ///
    explicit IApplication(const WindowLaunchProperties& launchProperties);

    virtual ~IApplication();

    IApplication(const IApplication&)            = delete;
    IApplication& operator=(const IApplication&) = delete;
    IApplication(IApplication&&)                 = delete;
    IApplication& operator=(IApplication&&)      = delete;

    ///
    /// @brief The primary window owned by this application.
    /// @return Window* Non-owning pointer to the primary window.
    ///
    [[nodiscard]] Window* GetWindow() const { return _window.get(); }

    ///
    /// @brief The Vulkan renderer owned by this application.
    /// @return Render::Renderer& Reference to the renderer.
    ///
    [[nodiscard]] Render::Renderer& GetRenderer() { return _renderer; }

    ///
    /// @brief The ECS world owned by this application.
    /// @return World& Reference to the world.
    ///
    [[nodiscard]] World& GetWorld() { return _world; }

    ///
    /// @brief Runs the application: staged Vulkan initialization, the standard
    ///        render systems, OnCreate(), then the event/tick loop until the
    ///        window is closed or OnClose() is called.
    /// @return int Exit code (0 on clean shutdown, nonzero on initialization
    ///         failure).
    ///
    int Run();

    ///
    /// @brief Called once after the renderer is initialized and before the
    ///        first frame. Subclasses upload assets and spawn scene entities.
    ///
    virtual void OnCreate() = 0;

    ///
    /// @brief Called once per frame, before the ECS systems tick.
    /// @param deltaTime Duration of the previous frame in seconds.
    ///
    virtual void OnFrame(Float32 deltaTime) {}

    ///
    /// @brief Requests that the application shut down.
    /// @param force When true the loop exits as soon as the current frame is
    ///        complete, skipping remaining per-frame work.
    /// @note The default implementation sets the close request; override to add
    ///       shutdown work.
    ///
    virtual void OnClose(bool force = false) { _closeRequested = true; }

protected:
    ///
    /// @brief The primary window; created in the constructor.
    ///
    std::unique_ptr<Window> _window;

    ///
    /// @brief The Vulkan renderer; initialized by Run().
    ///
    Render::Renderer _renderer;

    ///
    /// @brief The ECS world; the standard render systems are registered by Run().
    ///
    World _world;

private:
    ///
    /// @brief Destroys the presentation surface in the canonical Vulkan order
    ///        (swapchain, surface, device tier).
    /// @note Idempotent; a no-op when no surface was created.
    ///
    void DestroySurface();

    ///
    /// @brief The presentation surface for the primary window; created by Run()
    ///        and destroyed by DestroySurface().
    ///
    VkSurfaceKHR _surface{VK_NULL_HANDLE};

    ///
    /// @brief Set by OnClose; checked at the top of every frame.
    ///
    Bool _closeRequested{false};

    ///
    /// @brief Last window size published to the renderer; polled every frame
    ///        so the swapchain tracks resizes.
    ///
    Vec2u _windowExtent{0, 0};
};

} // namespace Tez
