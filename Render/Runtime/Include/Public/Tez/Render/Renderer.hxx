#pragma once

#include <Tez/Core/Types.hxx>
#include <Tez/Render/Scene.hxx>
#include <Tez/Render/Types.hxx>
#include <memory>
#include <vulkan/vulkan.h>

namespace Tez::Render
{

///
/// @brief Public Vulkan rendering facade: owns the device tier and the frame-scoped
///        scene storage. Driven by ECS systems; never exposes Vk* types.
/// @note Not thread-safe; drive it from the application thread.
///
class Renderer
{
public:
    ///
    /// @brief Default constructor for the staged initialization path.
    /// @note Call CreateInstance(), BindSurface() and Initialize() in that
    ///       order to present into a caller-created surface.
    ///
    Renderer();

    ///
    /// @brief One-shot constructor binding the renderer to its present surface.
    /// @param surface The surface to present to, created and owned by the
    ///        caller (e.g. the Application layer); it must outlive the renderer.
    ///
    explicit Renderer(VkSurfaceKHR surface);

    ~Renderer();

    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;

    ///
    /// @brief Creates only the Vulkan instance, with the surface extensions
    ///        enabled so a presentation surface can be created against it.
    /// @return true on success.
    ///
    Bool CreateInstance();

    ///
    /// @brief The owning VkInstance, so the caller can create a presentation
    ///        surface (e.g. SDL_Vulkan_CreateSurface) before Initialize().
    /// @return VkInstance The instance handle, or VK_NULL_HANDLE when not
    ///        created yet.
    ///
    [[nodiscard]] VkInstance GetInstance() const;

    ///
    /// @brief Binds the caller-created presentation surface.
    /// @param surface The surface to present to, created and owned by the
    ///        caller; it must outlive the renderer.
    /// @note Must precede Initialize().
    ///
    void BindSurface(VkSurfaceKHR surface);

    ///
    /// @brief Publishes the host window's current client size to the impl.
    /// @param extent Width and height in pixels, as reported by the window.
    /// @note On Wayland the driver's surface extent is undefined until the
    ///       first presented buffer, so the impl uses this as the
    ///       authoritative swapchain size (and its resize trigger) until then.
    ///
    void SetWindowExtent(Vec2u extent);

    ///
    /// @brief Creates the device tier (physical device, logical device, queues)
    ///        and the persistent frame resources (swapchain, pipelines).
    /// @return true on success.
    /// @note Completes a staged initialization started by CreateInstance();
    ///       creates the instance first when it was not created yet.
    ///
    Bool Initialize();

    ///
    /// @brief Uploads the current frame scene and records, submits and presents it.
    /// @note Called by RenderSystem once per frame, after SceneBuildSystem has run.
    ///
    void RenderFrame();

    ///
    /// @brief Waits for the device and destroys the swapchain and frame
    ///        resources, leaving the instance alive.
    /// @note Call this before destroying the bound presentation surface;
    ///        finish the teardown with Shutdown(). Idempotent.
    ///
    void EndPresentation();

    ///
    /// @brief Tears down the device tier and reclaims frame-scoped memory.
    ///
    void Shutdown();

    ///
    /// @brief The frame-scoped scene snapshot, written by SceneBuildSystem.
    /// @return SceneSnapshot& A reference to the current frame's scene.
    ///
    SceneSnapshot& FrameScene() { return _frameScene; }

    ///
    /// @brief The client extent the last (or upcoming) swapchain renders at.
    /// @return Vec2u Width and height in pixels.
    ///
    Vec2u GetFrameExtent() const;

    ///
    /// @brief Whether the device tier needs a full recreation.
    /// @return true if the last Vulkan call reported device loss.
    ///
    Bool IsDeviceLost() const;

    ///
    /// @brief Uploads a mesh asset and returns its id.
    /// @param data The vertex/index payload (CPU spans, valid until return).
    /// @return AssetId The new mesh id, or kInvalidAssetId on failure.
    ///
    AssetId CreateMesh(const MeshData& data);

    ///
    /// @brief Registers a material asset and returns its id.
    /// @param data The material payload (phase 1: base color + draw flags).
    /// @return AssetId The new material id, or kInvalidAssetId on failure.
    ///
    AssetId CreateMaterial(const MaterialData& data);

private:
    VkSurfaceKHR _surface{VK_NULL_HANDLE};
    SceneSnapshot _frameScene;

    std::unique_ptr<class RendererImpl> _impl;
};

} // namespace Tez::Render
