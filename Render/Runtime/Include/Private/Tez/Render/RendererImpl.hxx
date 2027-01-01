#pragma once

#include <Tez/Core/Math.hxx>
#include <Tez/Core/Memory.hxx>
#include <Tez/Core/Types.hxx>
#include <Tez/Render/Scene.hxx>
#include <Tez/Render/Types.hxx>
#include <Tez/Render/Vulkan/Device.hxx>
#include <array>
#include <memory>
#include <vector>
#include <vulkan/vulkan.h>

namespace Tez::Render
{

///
/// @brief Number of frames allowed in flight between the CPU and the GPU.
///
inline constexpr SizeT kInFlightFrames = 2;

///
/// @brief Pipeline variants, one per (double-sided, transparent) combination.
///
enum class PipelineKey : UInt8
{
    Opaque                 = 0,
    OpaqueDoubleSided      = 1,
    Transparent            = 2,
    TransparentDoubleSided = 3
};

///
/// @brief CPU mirror of an uploaded mesh asset: one buffer pair and its index count.
/// @note Assets are issued from one and never destroyed in phase 1, so the asset
///       tables stay dense; AssetId one maps to element zero.
///
struct MeshAsset
{
    VkBuffer       vertexBuffer{VK_NULL_HANDLE};
    VkDeviceMemory vertexMemory{VK_NULL_HANDLE};
    VkBuffer       indexBuffer{VK_NULL_HANDLE};
    VkDeviceMemory indexMemory{VK_NULL_HANDLE};
    VkDeviceSize   vertexCount{0};
    VkDeviceSize   indexCount{0};
    VkIndexType    indexType{VK_INDEX_TYPE_UINT32};
};

///
/// @brief CPU mirror of a registered material asset (push-constant payload).
///
struct MaterialAsset
{
    MaterialData data{};
};

///
/// @brief Synchronization objects for one in-flight frame.
///
struct FrameData
{
    VkFence    fence{VK_NULL_HANDLE};
    VkSemaphore imageAvailable{VK_NULL_HANDLE};
};

///
/// @brief The Vulkan engine hidden behind Renderer: owns the device tier, swapchain,
///        render targets, pipelines, frame upload buffers and the frame sync loop.
/// @note Not thread-safe; drive it from the application thread.
///
class RendererImpl
{
public:
    ///
    /// @brief Default constructor for the staged initialization path.
    /// @note Call CreateInstance(), BindSurface() and Initialize() in that
    ///       order to present into a caller-created surface.
    ///
    RendererImpl() = default;

    ///
    /// @brief One-shot constructor binding the impl to its present surface.
    /// @param surface The surface to present to, owned by the caller.
    ///
    explicit RendererImpl(VkSurfaceKHR surface)
        : _surface(surface)
    {
    }

    ~RendererImpl();

    RendererImpl(const RendererImpl&)            = delete;
    RendererImpl& operator=(const RendererImpl&) = delete;

    ///
    /// @brief Creates only the Vulkan instance, with the surface extensions
    ///        enabled so a presentation surface can be created against it.
    /// @return true on success.
    ///
    [[nodiscard]] Bool CreateInstance();

    ///
    /// @return VkInstance The owning instance, or VK_NULL_HANDLE when not
    ///        created yet.
    ///
    [[nodiscard]] VkInstance GetInstance() const
    {
        return _device != nullptr ? _device->GetInstance() : VK_NULL_HANDLE;
    }

    ///
    /// @brief Binds the caller-created presentation surface.
    /// @param surface The surface to present to; owned by the caller.
    /// @note Must precede Initialize(); safe to call before or after
    ///       CreateInstance().
    ///
    void BindSurface(VkSurfaceKHR surface);

    ///
    /// @brief Publishes the host window's current client size.
    /// @param extent Width and height in pixels, as reported by the window.
    /// @note On Wayland the driver's surface extent is undefined until the
    ///       first presented buffer, so the impl uses this as the authoritative
    ///       swapchain size (and its resize trigger) until then.
    ///
    void SetWindowExtent(Vec2u extent) { _windowExtent = extent; }

    ///
    /// @brief Builds the device tier and all persistent Vulkan resources.
    /// @return true on success.
    /// @note Completes a staged initialization started by CreateInstance();
    ///       creates the instance first when it was not created yet.
    ///
    Bool Initialize();

    ///
    /// @brief Waits for the device and destroys the swapchain and frame
    ///        resources, leaving the instance and device tier alive.
    /// @note Call this before the caller destroys the bound presentation
    ///        surface; finish the teardown with Shutdown(). Idempotent.
    ///
    void EndPresentation();

    ///
    /// @brief Uploads the frame snapshot, records, submits and presents one frame.
    /// @param scene The frame-scoped scene snapshot written by SceneBuildSystem.
    ///
    void RenderFrame(const SceneSnapshot& scene);

    ///
    /// @brief Tears down every persistent Vulkan resource and the device tier.
    ///
    void Shutdown();

    ///
    /// @return Vec2u The client extent the current swapchain renders at.
    ///
    [[nodiscard]] Vec2u GetFrameExtent() const { return _extent; }

    ///
    /// @return true when the last Vulkan call reported device loss.
    ///
    [[nodiscard]] Bool IsDeviceLost() const { return _deviceLost; }

    ///
    /// @brief Uploads a mesh asset to the GPU.
    /// @param data The vertex/index payload (CPU spans, valid until return).
    /// @return AssetId The new mesh id, or kInvalidAssetId on failure.
    ///
    AssetId CreateMesh(const MeshData& data);

    ///
    /// @brief Registers a material asset.
    /// @param data The material payload.
    /// @return AssetId The new material id, or kInvalidAssetId on failure.
    ///
    AssetId CreateMaterial(const MaterialData& data);

private:
    VkFormat  SelectDepthFormat();
    void      CreateRenderPass();
    void      RebuildSwapchain();
    void      DestroySwapchainTargets();
    void      DestroyFrameResources();
    void      CreateDepthTarget(VkExtent2D extent);
    void      CreateUploadBuffers();
    void      CreatePipelines();
    void      CreateFrameResources();
    void      DestroyAssetTables();

    Vec2u       QuerySurfaceExtent() const;
    PipelineKey PipelineKeyFor(RenderFlag flags) const;
    void        GrowInstanceBuffer(UInt32 frame, SizeT requiredCount);
    void        UploadFrameData(UInt32 frame, const SceneSnapshot& scene);
    VkDeviceMemory AllocateMemory(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties);
    VkResult     CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                              VkMemoryPropertyFlags properties, VkBuffer& outBuffer,
                              VkDeviceMemory& outMemory);

    VkSurfaceKHR _surface{VK_NULL_HANDLE};
    std::unique_ptr<Vulkan::Device> _device;
    Bool  _deviceLost{false};

    VkPhysicalDeviceMemoryProperties _memoryProperties{};

    Vec2u              _extent{0, 0};
    Vec2u              _windowExtent{0, 0}; /// host window size; authoritative on Wayland
    VkSurfaceFormatKHR _surfaceFormat{};
    VkSwapchainKHR     _swapchain{VK_NULL_HANDLE};
    std::vector<VkImageView>   _imageViews;
    std::vector<VkImage>       _swapchainImages;
    std::vector<VkFramebuffer> _framebuffers;
    /// One per swapchain image: presentation may still hold it after the frame fence signals.
    std::vector<VkSemaphore>   _renderFinished;
    VkRenderPass    _renderPass{VK_NULL_HANDLE};
    VkFormat        _depthFormat{VK_FORMAT_UNDEFINED};
    VkImage         _depthImage{VK_NULL_HANDLE};
    VkImageView     _depthView{VK_NULL_HANDLE};
    VkDeviceMemory  _depthMemory{VK_NULL_HANDLE};

    VkPipelineLayout      _pipelineLayout{VK_NULL_HANDLE};
    VkDescriptorSetLayout _descriptorSetLayout{VK_NULL_HANDLE};
    std::array<VkPipeline, 4> _pipelines{};

    /// Everything the CPU rewrites each frame exists once per frame in flight.
    std::array<VkBuffer, kInFlightFrames> _instanceBuffer{};
    std::array<VkDeviceMemory, kInFlightFrames> _instanceMemory{};
    std::array<SizeT, kInFlightFrames> _instanceCapacity{}; /// in 64-byte matrices
    std::array<VkBuffer, kInFlightFrames> _cameraBuffer{};
    std::array<VkDeviceMemory, kInFlightFrames> _cameraMemory{};
    std::array<VkBuffer, kInFlightFrames> _lightBuffer{};
    std::array<VkDeviceMemory, kInFlightFrames> _lightMemory{};

    VkDescriptorPool _descriptorPool{VK_NULL_HANDLE};
    std::array<VkDescriptorSet, kInFlightFrames> _descriptorSets{};

    VkCommandPool                              _commandPool{VK_NULL_HANDLE};
    std::array<VkCommandBuffer, kInFlightFrames> _commandBuffers{};
    std::array<FrameData, kInFlightFrames>         _frames{};
    UInt32 _frameIndex{0};

    std::vector<MeshAsset>     _meshes;
    std::vector<MaterialAsset> _materials;
};

} // namespace Tez::Render
