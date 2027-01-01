#include <BaseSpv.hxx>
#include <Tez/Render/RendererImpl.hxx>
#include <Tez/Render/Vulkan/Error.hxx>
#include <algorithm>
#include <cstring>
#include <format>
#include <unordered_map>

namespace Tez::Render
{

namespace
{

///
/// @brief CPU-side push-constant payload; layout must match the Slang PushConstants
///        block (vec4 at offset 0, uint at offset 16 under the standard uniform
///        layout rules).
///
struct PushConstants
{
    Vec4f  baseColor{1.0f, 1.0f, 1.0f, 1.0f};
    UInt32 flags{0};
};

constexpr UInt32 kCameraBinding   = 0;
constexpr UInt32 kLightsBinding   = 1;
constexpr UInt32 kInstancesBinding = 2;

} // namespace

RendererImpl::~RendererImpl()
{
    Shutdown();
}

Bool RendererImpl::CreateInstance()
{
    TEZ_HARD_ASSERT(_device == nullptr, "RendererImpl::CreateInstance may only be called once.");

    Vulkan::DeviceOptions options;
    options.enableValidation = true;
    _device                  = std::make_unique<Vulkan::Device>();
    return _device->CreateInstance(options);
}

void RendererImpl::BindSurface(VkSurfaceKHR surface)
{
    _surface = surface;
    if (_device != nullptr) _device->BindSurface(surface);
}

Bool RendererImpl::Initialize()
{
    TEZ_HARD_ASSERT(_device == nullptr || !_device->HasDevices(),
                    "RendererImpl::Initialize may only be called once.");

    if (_device == nullptr)
        TEZ_HARD_ASSERT(CreateInstance(), "RendererImpl::Initialize: instance creation failed.");
    if (_surface != VK_NULL_HANDLE && !_device->HasSurface())
        _device->BindSurface(_surface);
    TEZ_HARD_ASSERT(_device->CreateDevices(), "RendererImpl::Initialize: device creation failed.");

    TEZ_LOG_INFO(std::format("Render: using Vulkan device '{}'", _device->GetDeviceName()));

    vkGetPhysicalDeviceMemoryProperties(_device->GetPhysicalDevice(), &_memoryProperties);

    _depthFormat = SelectDepthFormat();
    RebuildSwapchain();
    CreateUploadBuffers();
    CreatePipelines();
    CreateFrameResources();

    return true;
}

void RendererImpl::DestroyFrameResources()
{
    if (_device == nullptr) return;
    const VkDevice device = _device->GetLogicalDevice();

    if (device != VK_NULL_HANDLE && !_deviceLost) vkDeviceWaitIdle(device);

    if (_descriptorPool != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorPool(device, _descriptorPool, nullptr);
        _descriptorPool = VK_NULL_HANDLE;
        _descriptorSet  = VK_NULL_HANDLE;
    }

    DestroyAssetTables();

    if (_instanceBuffer != VK_NULL_HANDLE)
    {
        vkDestroyBuffer(device, _instanceBuffer, nullptr);
        vkFreeMemory(device, _instanceMemory, nullptr);
        _instanceBuffer = VK_NULL_HANDLE;
        _instanceMemory = VK_NULL_HANDLE;
        _instanceCapacity = 0;
    }
    if (_cameraBuffer != VK_NULL_HANDLE)
    {
        vkDestroyBuffer(device, _cameraBuffer, nullptr);
        vkFreeMemory(device, _cameraMemory, nullptr);
        _cameraBuffer = VK_NULL_HANDLE;
        _cameraMemory = VK_NULL_HANDLE;
    }
    if (_lightBuffer != VK_NULL_HANDLE)
    {
        vkDestroyBuffer(device, _lightBuffer, nullptr);
        vkFreeMemory(device, _lightMemory, nullptr);
        _lightBuffer = VK_NULL_HANDLE;
        _lightMemory = VK_NULL_HANDLE;
    }

    for (VkPipeline pipeline : _pipelines)
        if (pipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, pipeline, nullptr);
    _pipelines = {};
    if (_pipelineLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(device, _pipelineLayout, nullptr);
        _pipelineLayout = VK_NULL_HANDLE;
    }
    if (_descriptorSetLayout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(device, _descriptorSetLayout, nullptr);
        _descriptorSetLayout = VK_NULL_HANDLE;
    }

    if (_commandPool != VK_NULL_HANDLE)
    {
        for (VkCommandBuffer commandBuffer : _commandBuffers)
            if (commandBuffer != VK_NULL_HANDLE)
                vkFreeCommandBuffers(device, _commandPool, 1, &commandBuffer);
        _commandBuffers = {};
        vkDestroyCommandPool(device, _commandPool, nullptr);
        _commandPool = VK_NULL_HANDLE;
    }

    for (FrameData& frame : _frames)
    {
        if (frame.fence != VK_NULL_HANDLE) vkDestroyFence(device, frame.fence, nullptr);
        if (frame.imageAvailable != VK_NULL_HANDLE) vkDestroySemaphore(device, frame.imageAvailable, nullptr);
        if (frame.renderFinished != VK_NULL_HANDLE) vkDestroySemaphore(device, frame.renderFinished, nullptr);
    }
    _frames = {};

    DestroySwapchainTargets();
    if (_renderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(device, _renderPass, nullptr);
        _renderPass = VK_NULL_HANDLE;
    }

}

void RendererImpl::EndPresentation()
{
    DestroyFrameResources();
}

void RendererImpl::Shutdown()
{
    DestroyFrameResources();

    if (_device != nullptr)
    {
        _device.reset();
        _deviceLost = false;
    }
}

void RendererImpl::RenderFrame(const SceneSnapshot& scene)
{
    if (_device == nullptr || _deviceLost) return;
    const VkDevice device = _device->GetLogicalDevice();

    const Vec2u size =
        (_windowExtent.x != 0 && _windowExtent.y != 0) ? _windowExtent : QuerySurfaceExtent();
    if (size.x != 0 && size.y != 0 && (size.x != _extent.x || size.y != _extent.y))
        RebuildSwapchain();
    if (_framebuffers.empty())
    {
        if (size.x == 0 || size.y == 0) return;
        RebuildSwapchain();
        if (_framebuffers.empty()) return;
    }

    const UInt32 frame = _frameIndex % static_cast<UInt32>(kInFlightFrames);

    const VkResult waitResult = vkWaitForFences(device, 1, &_frames[frame].fence, VK_TRUE, UINT64_MAX);
    if (waitResult == VK_ERROR_DEVICE_LOST)
    {
        _deviceLost = true;
        TEZ_LOG_ERROR("Render::RendererImpl: device lost while waiting on frame fence.");
        return;
    }
    TEZ_VK_CHECK(waitResult);
    TEZ_VK_CHECK(vkResetFences(device, 1, &_frames[frame].fence));

    UInt32 imageIndex = 0;
    VkResult acquireResult = vkAcquireNextImageKHR(device, _swapchain, UINT64_MAX,
                                                   _frames[frame].imageAvailable, VK_NULL_HANDLE,
                                                   &imageIndex);
    if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR || acquireResult == VK_SUBOPTIMAL_KHR)
    {
        RebuildSwapchain();
        if (_swapchain == VK_NULL_HANDLE) return;
        acquireResult = vkAcquireNextImageKHR(device, _swapchain, UINT64_MAX,
                                              _frames[frame].imageAvailable, VK_NULL_HANDLE,
                                              &imageIndex);
    }
    TEZ_VK_CHECK(acquireResult);

    if (_descriptorPool != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorPool(device, _descriptorPool, nullptr);
        _descriptorPool = VK_NULL_HANDLE;
        _descriptorSet  = VK_NULL_HANDLE;
    }

    VkDescriptorPoolSize poolSizes[2]
    {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}
    };
    VkDescriptorPoolCreateInfo poolInfo
    {
        VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        nullptr,
        0,
        1,
        2,
        poolSizes
    };
    TEZ_VK_CHECK(vkCreateDescriptorPool(device, &poolInfo, nullptr, &_descriptorPool));

    VkDescriptorSetAllocateInfo allocateInfo
    {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        nullptr,
        _descriptorPool,
        1,
        &_descriptorSetLayout
    };
    TEZ_VK_CHECK(vkAllocateDescriptorSets(device, &allocateInfo, &_descriptorSet));

    UploadFrameData(scene);

    VkDescriptorBufferInfo buffers[3]
    {
        {_cameraBuffer, 0, sizeof(CameraData)},
        {_lightBuffer, 0, VK_WHOLE_SIZE},
        {_instanceBuffer, 0, VK_WHOLE_SIZE}
    };

    VkWriteDescriptorSet writes[3];
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, _descriptorSet,
                 kCameraBinding, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &buffers[0], nullptr};
    writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, _descriptorSet,
                 kLightsBinding, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &buffers[1], nullptr};
    writes[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, _descriptorSet,
                 kInstancesBinding, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &buffers[2], nullptr};
    vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);

    VkCommandBuffer commandBuffer = _commandBuffers[frame];
    VkCommandBufferBeginInfo beginInfo
    {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        nullptr,
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        nullptr
    };
    TEZ_VK_CHECK(vkBeginCommandBuffer(commandBuffer, &beginInfo));

    VkBufferMemoryBarrier uploadBarriers[3]
    {
        {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_SHADER_READ_BIT,
         0, 0, _instanceBuffer, 0,
         scene.instances.Size() * sizeof(Mat4f)},
        {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_SHADER_READ_BIT,
         0, 0, _cameraBuffer, 0, sizeof(CameraData)},
        {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_SHADER_READ_BIT,
         0, 0, _lightBuffer, 0, VK_WHOLE_SIZE}
    };
    vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 3, uploadBarriers, 0, nullptr);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipelineLayout, 0,
                            1, &_descriptorSet, 0, nullptr);

    VkClearValue clearValues[2];
    clearValues[0].color.float32[0] = 0.05f;
    clearValues[0].color.float32[1] = 0.05f;
    clearValues[0].color.float32[2] = 0.10f;
    clearValues[0].color.float32[3] = 1.0f;
    clearValues[1].depthStencil.depth   = 1.0f;
    clearValues[1].depthStencil.stencil = 0;
    VkRenderPassBeginInfo passInfo
    {
        VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        nullptr,
        _renderPass,
        _framebuffers[imageIndex],
        {0, 0, _extent.x, _extent.y},
        2,
        clearValues
    };
    vkCmdBeginRenderPass(commandBuffer, &passInfo, VK_SUBPASS_CONTENTS_INLINE);

    Bool viewportsSet = false;
    for (SizeT i = 0; i < scene.batches.Size(); ++i)
    {
        const DrawBatch& batch = scene.batches[i];
        if (batch.count == 0) continue;

        const InstanceData& instance = scene.instances[batch.firstInstance].data;
        MeshAsset&         mesh      = _meshes[batch.meshId - 1];
        MaterialAsset&     material   = _materials[batch.materialId - 1];

        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          _pipelines[static_cast<SizeT>(PipelineKeyFor(instance.flags))]);

        if (!viewportsSet)
        {
            VkViewport viewport{0.0f, 0.0f,
                                static_cast<Float32>(_extent.x), static_cast<Float32>(_extent.y),
                                0.0f, 1.0f};
            VkRect2D scissor{{0, 0}, {_extent.x, _extent.y}};
            vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
            vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
            viewportsSet = true;
        }

        /// pOffsets must be a valid pointer even when every offset is zero:
        /// the NVIDIA driver (615.78) dereferences it without a NULL check and
        /// faults, despite the spec allowing pOffsets == NULL.
        VkDeviceSize vertexOffset = 0;
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, &mesh.vertexBuffer, &vertexOffset);
        vkCmdBindIndexBuffer(commandBuffer, mesh.indexBuffer, 0, mesh.indexType);

        PushConstants push{material.data.baseColor, static_cast<UInt32>(material.data.flags)};
        vkCmdPushConstants(commandBuffer, _pipelineLayout,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(PushConstants), &push);

        const UInt32 indexCount =
            batch.indexCount != 0 ? batch.indexCount : static_cast<UInt32>(mesh.indexCount);
        vkCmdDrawIndexed(commandBuffer, indexCount, batch.count, batch.firstIndex, 0,
                         batch.firstInstance);
    }

    vkCmdEndRenderPass(commandBuffer);

    TEZ_VK_CHECK(vkEndCommandBuffer(commandBuffer));

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submitInfo
    {
        VK_STRUCTURE_TYPE_SUBMIT_INFO,
        nullptr,
        1,
        &_frames[frame].imageAvailable,
        &waitStage,
        1,
        &commandBuffer,
        1,
        &_frames[frame].renderFinished
    };

    const VkResult submitResult = vkQueueSubmit(_device->GetGraphicsQueue(), 1, &submitInfo,
                                                _frames[frame].fence);
    if (submitResult == VK_ERROR_DEVICE_LOST)
    {
        _deviceLost = true;
        TEZ_LOG_ERROR("Render::RendererImpl: device lost on queue submit.");
        return;
    }
    TEZ_VK_CHECK(submitResult);

    VkPresentInfoKHR presentInfo
    {
        VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        nullptr,
        0,
        nullptr,
        1,
        &_swapchain,
        &imageIndex
    };
    const VkResult presentResult = vkQueuePresentKHR(_device->GetPresentQueue(), &presentInfo);
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR)
        RebuildSwapchain();
    else if (presentResult == VK_ERROR_DEVICE_LOST)
    {
        _deviceLost = true;
        TEZ_LOG_ERROR("Render::RendererImpl: device lost on present.");
    }
    else if (presentResult != VK_SUCCESS)
        TEZ_LOG_ERROR(std::format("Render::RendererImpl: present failed with '{}'.",
                                  Vulkan::ToString(presentResult)));

    ++_frameIndex;
    MemoryManager::Instance().ResetChunk<MemTagRenderFrame>();
}

void RendererImpl::UploadFrameData(const SceneSnapshot& scene)
{
    const VkDevice device = _device->GetLogicalDevice();

    const SizeT instanceCount = scene.instances.Size();
    if (instanceCount > 0)
    {
        GrowInstanceBuffer(instanceCount);

        Chunk* chunk = MemoryManager::Instance().GetOrCreateChunk<MemTagRenderFrame>();
        Handle<Mat4f> models = chunk->AllocateHandle<Mat4f>(instanceCount);
        Mat4f* stage          = models.Get();
        for (SizeT i = 0; i < instanceCount; ++i) stage[i] = scene.instances[i].data.model;

        void* mapped = nullptr;
        TEZ_VK_CHECK(vkMapMemory(device, _instanceMemory, 0, instanceCount * sizeof(Mat4f), 0,
                                 &mapped));
        std::memcpy(mapped, stage, instanceCount * sizeof(Mat4f));
        vkUnmapMemory(device, _instanceMemory);
    }

    void* mapped = nullptr;
    TEZ_VK_CHECK(vkMapMemory(device, _cameraMemory, 0, sizeof(CameraData), 0, &mapped));
    std::memcpy(mapped, &scene.camera, sizeof(CameraData));
    vkUnmapMemory(device, _cameraMemory);

    const SizeT lightCount = scene.lights.Size();
    /// The shader UBO reserves kMaxLights entries before the count, so the
    /// count must land past the full array, not past the live lights.
    const SizeT lightBytes = kMaxLights * sizeof(LightData) + sizeof(UInt32);
    TEZ_VK_CHECK(vkMapMemory(device, _lightMemory, 0, lightBytes, 0, &mapped));
    if (lightCount > 0) std::memcpy(mapped, scene.lights.Data(), lightCount * sizeof(LightData));
    const UInt32 count = static_cast<UInt32>(lightCount);
    std::memcpy(static_cast<Byte*>(mapped) + kMaxLights * sizeof(LightData), &count, sizeof(count));
    vkUnmapMemory(device, _lightMemory);
}

AssetId RendererImpl::CreateMesh(const MeshData& data)
{
    if (_device == nullptr)
    {
        TEZ_LOG_ERROR("Render::RendererImpl::CreateMesh: device not initialized.");
        return kInvalidAssetId;
    }
    TEZ_HARD_ASSERT(data.vertices.size() > 0 && data.indices.size() > 0,
                    "Render::RendererImpl::CreateMesh: mesh has no vertices or indices.");

    const VkDevice device = _device->GetLogicalDevice();
    const VkMemoryPropertyFlags hostVisible =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    MeshAsset asset;
    asset.vertexCount = data.vertices.size();
    asset.indexCount  = data.indices.size();
    asset.indexType   = VK_INDEX_TYPE_UINT32;

    TEZ_VK_CHECK(CreateBuffer(asset.vertexCount * sizeof(Vertex),
                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              hostVisible, asset.vertexBuffer, asset.vertexMemory));
    TEZ_VK_CHECK(CreateBuffer(asset.indexCount * sizeof(UInt32),
                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                              hostVisible, asset.indexBuffer, asset.indexMemory));

    void* mapped = nullptr;
    TEZ_VK_CHECK(vkMapMemory(device, asset.vertexMemory, 0, asset.vertexCount * sizeof(Vertex), 0,
                             &mapped));
    std::memcpy(mapped, data.vertices.data(), asset.vertexCount * sizeof(Vertex));
    vkUnmapMemory(device, asset.vertexMemory);

    TEZ_VK_CHECK(vkMapMemory(device, asset.indexMemory, 0, asset.indexCount * sizeof(UInt32), 0,
                             &mapped));
    std::memcpy(mapped, data.indices.data(), asset.indexCount * sizeof(UInt32));
    vkUnmapMemory(device, asset.indexMemory);

    _meshes.push_back(asset);
    return static_cast<AssetId>(_meshes.size());
}

AssetId RendererImpl::CreateMaterial(const MaterialData& data)
{
    if (_device == nullptr)
    {
        TEZ_LOG_ERROR("Render::RendererImpl::CreateMaterial: device not initialized.");
        return kInvalidAssetId;
    }

    _materials.push_back(MaterialAsset{data});
    return static_cast<AssetId>(_materials.size());
}

VkFormat RendererImpl::SelectDepthFormat()
{
    static const VkFormat candidates[] =
    {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D32_SFLOAT_S8_UINT,
        VK_FORMAT_D24_UNORM_S8_UINT
    };

    for (VkFormat candidate : candidates)
    {
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(_device->GetPhysicalDevice(), candidate, &properties);
        if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0)
            return candidate;
    }

    TEZ_HARD_ASSERT(false, "Render::RendererImpl: no suitable depth format found.");
    return VK_FORMAT_UNDEFINED;
}

void RendererImpl::CreateRenderPass()
{
    const VkDevice device = _device->GetLogicalDevice();

    VkAttachmentDescription attachments[2];
    attachments[0] =
    {
        0,
        _surfaceFormat.format,
        VK_SAMPLE_COUNT_1_BIT,
        /// STORE (not DONT_CARE): the attachment must survive the render pass,
        /// both for present (swapchain images) and for post-pass reads.
        VK_ATTACHMENT_LOAD_OP_CLEAR,
        VK_ATTACHMENT_STORE_OP_STORE,
        VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
    };
    attachments[1] =
    {
        0,
        _depthFormat,
        VK_SAMPLE_COUNT_1_BIT,
        VK_ATTACHMENT_LOAD_OP_CLEAR,
        VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        VK_ATTACHMENT_STORE_OP_DONT_CARE,
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
    };

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

    VkSubpassDescription subpass
    {
        0,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        0,
        nullptr,
        1,
        &colorRef,
        nullptr,
        &depthRef,
        0,
        nullptr
    };

    VkSubpassDependency dependencies[2];
    dependencies[0] =
    {
        VK_SUBPASS_EXTERNAL,
        0,
        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
        VK_DEPENDENCY_BY_REGION_BIT
    };
    dependencies[1] =
    {
        0,
        VK_SUBPASS_EXTERNAL,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
        0,
        VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_DEPENDENCY_BY_REGION_BIT
    };

    VkRenderPassCreateInfo passInfo
    {
        VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        nullptr,
        0,
        2,
        attachments,
        1,
        &subpass,
        2,
        dependencies
    };

    TEZ_VK_CHECK(vkCreateRenderPass(device, &passInfo, nullptr, &_renderPass));
}

///
/// @brief Reads the surface's current window extent (0x0 when no surface,
///        device lost, or the extent is undefined).
///
Vec2u RendererImpl::QuerySurfaceExtent() const
{
    if (_device == nullptr || _deviceLost || !_device->HasSurface())
        return Vec2u(0, 0);

    VkSurfaceCapabilitiesKHR capabilities;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(_device->GetPhysicalDevice(),
                                                   _device->GetSurface(),
                                                   &capabilities) != VK_SUCCESS)
        return Vec2u(0, 0);

    const VkExtent2D extent = capabilities.currentExtent;
    if (extent.width == 0xFFFFFFFFu || extent.height == 0xFFFFFFFFu)
        return Vec2u(0, 0);

    return Vec2u(extent.width, extent.height);
}

void RendererImpl::RebuildSwapchain()
{
    if (_device == nullptr || _deviceLost) return;

    /// On Wayland the driver's current extent is undefined until we have
    /// presented a buffer, and we cannot present until the swapchain exists;
    /// the host window size breaks the cycle.
    const Vec2u size =
        (_windowExtent.x != 0 && _windowExtent.y != 0) ? _windowExtent : QuerySurfaceExtent();
    if (size.x == 0 || size.y == 0) return;

    TEZ_VK_CHECK(vkDeviceWaitIdle(_device->GetLogicalDevice()));
    DestroySwapchainTargets();

    const VkDevice         device   = _device->GetLogicalDevice();
    const VkPhysicalDevice physical = _device->GetPhysicalDevice();

    VkSurfaceCapabilitiesKHR capabilities;
    TEZ_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, _device->GetSurface(),
                                                            &capabilities));

    VkExtent2D extent{size.x, size.y};
    extent.width = std::max<UInt32>(capabilities.minImageExtent.width,
                                    std::min<UInt32>(extent.width,
                                                     capabilities.maxImageExtent.width));
    extent.height = std::max<UInt32>(capabilities.minImageExtent.height,
                                     std::min<UInt32>(extent.height,
                                                      capabilities.maxImageExtent.height));

    UInt32 formatCount = 0;
    TEZ_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, _device->GetSurface(),
                                                      &formatCount, nullptr));
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    TEZ_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, _device->GetSurface(),
                                                      &formatCount, formats.data()));
    _surfaceFormat = formats[0];
    for (const auto& format : formats)
        if (format.format == VK_FORMAT_B8G8R8A8_SRGB &&
            format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            _surfaceFormat = format;
            break;
        }

    if (_renderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(device, _renderPass, nullptr);
        _renderPass = VK_NULL_HANDLE;
    }
    CreateRenderPass();

    UInt32 presentModeCount = 0;
    TEZ_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, _device->GetSurface(),
                                                           &presentModeCount, nullptr));
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    TEZ_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, _device->GetSurface(),
                                                           &presentModeCount,
                                                           presentModes.data()));
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    for (VkPresentModeKHR mode : presentModes)
        if (mode == VK_PRESENT_MODE_FIFO_KHR) { presentMode = mode; break; }

    /// Triple buffering so the two in-flight frames never stall the swapchain.
    UInt32 imageCount = std::max<UInt32>(capabilities.minImageCount + 1,
                                         static_cast<UInt32>(kInFlightFrames) + 1);
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount)
        imageCount = capabilities.maxImageCount;

    VkSwapchainCreateInfoKHR swapchainInfo
    {
        VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        nullptr,
        0,
        _device->GetSurface(),
        imageCount,
        _surfaceFormat.format,
        _surfaceFormat.colorSpace,
        extent,
        1,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        VK_SHARING_MODE_EXCLUSIVE,
        1,
        nullptr,
        capabilities.currentTransform,
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        presentMode,
        VK_FALSE,
        VK_NULL_HANDLE
    };
    TEZ_VK_CHECK(vkCreateSwapchainKHR(device, &swapchainInfo, nullptr, &_swapchain));

    TEZ_VK_CHECK(vkGetSwapchainImagesKHR(device, _swapchain, &imageCount, nullptr));
    _swapchainImages.resize(imageCount);
    TEZ_VK_CHECK(vkGetSwapchainImagesKHR(device, _swapchain, &imageCount, _swapchainImages.data()));

    _imageViews.resize(imageCount);
    for (UInt32 i = 0; i < imageCount; ++i)
    {
        VkImageViewCreateInfo viewInfo
        {
            VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            nullptr,
            0,
            _swapchainImages[i],
            VK_IMAGE_VIEW_TYPE_2D,
            _surfaceFormat.format,
            {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
             VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY},
            {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}
        };
        TEZ_VK_CHECK(vkCreateImageView(device, &viewInfo, nullptr, &_imageViews[i]));
    }

    CreateDepthTarget(extent);

    _framebuffers.resize(imageCount);
    for (UInt32 i = 0; i < imageCount; ++i)
    {
        VkImageView attachments[2]
        {
            _imageViews[i],
            _depthView
        };
        VkFramebufferCreateInfo framebufferInfo
        {
            VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            nullptr,
            0,
            _renderPass,
            2,
            attachments,
            extent.width,
            extent.height,
            1
        };
        TEZ_VK_CHECK(vkCreateFramebuffer(device, &framebufferInfo, nullptr, &_framebuffers[i]));
    }

    _extent = {extent.width, extent.height};
    TEZ_LOG_INFO(std::format("Render: swapchain created at {}x{} ({} images, format {})",
                             _extent.x, _extent.y, imageCount,
                             static_cast<UInt32>(_surfaceFormat.format)));
}

void RendererImpl::DestroySwapchainTargets()
{
    if (_device == nullptr) return;
    const VkDevice device = _device->GetLogicalDevice();

    for (VkFramebuffer framebuffer : _framebuffers)
        if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(device, framebuffer, nullptr);
    _framebuffers.clear();

    for (VkImageView imageView : _imageViews)
        if (imageView != VK_NULL_HANDLE) vkDestroyImageView(device, imageView, nullptr);
    _imageViews.clear();

    if (_swapchain != VK_NULL_HANDLE)
    {
        vkDestroySwapchainKHR(device, _swapchain, nullptr);
        _swapchain = VK_NULL_HANDLE;
    }
    _swapchainImages.clear();

    if (_depthImage != VK_NULL_HANDLE)
    {
        vkDestroyImage(device, _depthImage, nullptr);
        vkFreeMemory(device, _depthMemory, nullptr);
        _depthImage  = VK_NULL_HANDLE;
        _depthMemory = VK_NULL_HANDLE;
    }
    if (_depthView != VK_NULL_HANDLE)
    {
        vkDestroyImageView(device, _depthView, nullptr);
        _depthView = VK_NULL_HANDLE;
    }

    _extent = {0, 0};
}

void RendererImpl::CreateDepthTarget(VkExtent2D extent)
{
    const VkDevice device = _device->GetLogicalDevice();

    VkImageCreateInfo imageInfo
    {
        VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        nullptr,
        0,
        VK_IMAGE_TYPE_2D,
        _depthFormat,
        {extent.width, extent.height, 1},
        1,
        1,
        VK_SAMPLE_COUNT_1_BIT,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        VK_SHARING_MODE_EXCLUSIVE,
        0,
        nullptr,
        VK_IMAGE_LAYOUT_UNDEFINED
    };
    TEZ_VK_CHECK(vkCreateImage(device, &imageInfo, nullptr, &_depthImage));

    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(device, _depthImage, &requirements);
    _depthMemory = AllocateMemory(requirements.size, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    TEZ_VK_CHECK(vkBindImageMemory(device, _depthImage, _depthMemory, 0));

    VkImageViewCreateInfo viewInfo
    {
        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        nullptr,
        0,
        _depthImage,
        VK_IMAGE_VIEW_TYPE_2D,
        _depthFormat,
        {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
         VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY},
        {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}
    };
    TEZ_VK_CHECK(vkCreateImageView(device, &viewInfo, nullptr, &_depthView));
}

void RendererImpl::CreateUploadBuffers()
{
    const VkDevice device = _device->GetLogicalDevice();
    const VkMemoryPropertyFlags hostVisible =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    GrowInstanceBuffer(1024);

    TEZ_VK_CHECK(CreateBuffer(sizeof(CameraData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostVisible,
                              _cameraBuffer, _cameraMemory));
    TEZ_VK_CHECK(CreateBuffer(kMaxLights * sizeof(LightData) + sizeof(UInt32),
                              VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostVisible, _lightBuffer,
                              _lightMemory));
}

void RendererImpl::GrowInstanceBuffer(SizeT requiredCount)
{
    if (_instanceBuffer != VK_NULL_HANDLE && requiredCount <= _instanceCapacity) return;

    const VkDevice device = _device->GetLogicalDevice();
    if (_instanceBuffer != VK_NULL_HANDLE)
    {
        TEZ_VK_CHECK(vkDeviceWaitIdle(device));
        vkDestroyBuffer(device, _instanceBuffer, nullptr);
        vkFreeMemory(device, _instanceMemory, nullptr);
        _instanceBuffer   = VK_NULL_HANDLE;
        _instanceMemory   = VK_NULL_HANDLE;
        _instanceCapacity = 0;
    }

    _instanceCapacity = std::max<SizeT>(requiredCount, _instanceCapacity == 0 ? 1024
                                                                              : _instanceCapacity * 2);

    TEZ_VK_CHECK(CreateBuffer(_instanceCapacity * sizeof(Mat4f), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              _instanceBuffer, _instanceMemory));
}

void RendererImpl::CreatePipelines()
{
    const VkDevice device = _device->GetLogicalDevice();

    VkShaderModuleCreateInfo shaderInfo
    {
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        nullptr,
        0,
        kBaseSpvSize,
        reinterpret_cast<const uint32_t*>(kBaseSpvData)
    };
    VkShaderModule shaderModule = VK_NULL_HANDLE;
    TEZ_VK_CHECK(vkCreateShaderModule(device, &shaderInfo, nullptr, &shaderModule));

    VkDescriptorSetLayoutBinding bindings[3]
    {
        {kCameraBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {kLightsBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
         VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {kInstancesBinding, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
         VK_SHADER_STAGE_VERTEX_BIT, nullptr}
    };
    VkDescriptorSetLayoutCreateInfo setLayoutInfo
    {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        nullptr,
        0,
        3,
        bindings
    };
    TEZ_VK_CHECK(vkCreateDescriptorSetLayout(device, &setLayoutInfo, nullptr,
                                              &_descriptorSetLayout));

    VkPushConstantRange pushConstantRange
    {
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
        0,
        sizeof(PushConstants)
    };
    VkPipelineLayoutCreateInfo layoutInfo
    {
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        nullptr,
        0,
        1,
        &_descriptorSetLayout,
        1,
        &pushConstantRange
    };
    TEZ_VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &_pipelineLayout));

    VkVertexInputBindingDescription vertexBinding
    {
        0,
        sizeof(Vertex),
        VK_VERTEX_INPUT_RATE_VERTEX
    };
    VkVertexInputAttributeDescription vertexAttributes[3]
    {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, 24}
    };
    VkPipelineVertexInputStateCreateInfo vertexInput
    {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        nullptr,
        0,
        1,
        &vertexBinding,
        3,
        vertexAttributes
    };

    VkPipelineInputAssemblyStateCreateInfo inputAssembly
    {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        nullptr,
        0,
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        VK_FALSE
    };

    VkViewport viewportPlaceholder{0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    VkRect2D scissorPlaceholder{{0, 0}, {1, 1}};
    VkPipelineViewportStateCreateInfo viewportState
    {
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        nullptr,
        0,
        1,
        &viewportPlaceholder,
        1,
        &scissorPlaceholder
    };
    VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamicState
    {
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        nullptr,
        0,
        2,
        dynamicStates
    };

    VkPipelineColorBlendAttachmentState blendAttachment
    {
        VK_FALSE,
        VK_BLEND_FACTOR_ONE,
        VK_BLEND_FACTOR_ZERO,
        VK_BLEND_OP_ADD,
        VK_BLEND_FACTOR_ONE,
        VK_BLEND_FACTOR_ZERO,
        VK_BLEND_OP_ADD,
        0xF
    };
    VkPipelineColorBlendStateCreateInfo blendState
    {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        nullptr,
        0,
        VK_FALSE,
        VK_LOGIC_OP_COPY,
        1,
        &blendAttachment,
        {0.0f, 0.0f, 0.0f, 0.0f}
    };

    VkPipelineDepthStencilStateCreateInfo depthState
    {
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        nullptr,
        0,
        VK_TRUE,
        VK_TRUE,
        VK_COMPARE_OP_LESS,
        VK_FALSE,
        VK_FALSE,
        {VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_NEVER, 0, 0, 0},
        {VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_NEVER, 0, 0, 0},
        0.0f,
        1.0f
    };

    VkPipelineShaderStageCreateInfo stages[2]
    {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_VERTEX_BIT, shaderModule, "baseVS", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_FRAGMENT_BIT, shaderModule, "baseFS", nullptr}
    };

    for (UInt32 key = 0; key < 4; ++key)
    {
        const Bool transparent = (key & 2) != 0;
        const Bool doubleSided = (key & 1) != 0;

        if (transparent)
        {
            blendAttachment.blendEnable            = VK_TRUE;
            blendAttachment.srcColorBlendFactor    = VK_BLEND_FACTOR_SRC_ALPHA;
            blendAttachment.dstColorBlendFactor    = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blendAttachment.srcAlphaBlendFactor    = VK_BLEND_FACTOR_ONE;
            blendAttachment.dstAlphaBlendFactor    = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        }

        VkPipelineRasterizationStateCreateInfo rasterization
        {
            VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            nullptr,
            0,
            VK_FALSE,
            VK_FALSE,
            VK_POLYGON_MODE_FILL,
            doubleSided ? VK_CULL_MODE_NONE : VK_CULL_MODE_FRONT_BIT,
            VK_FRONT_FACE_COUNTER_CLOCKWISE,
            VK_FALSE,
            0.0f,
            0.0f,
            1.0f,
            1.0f
        };

        VkGraphicsPipelineCreateInfo pipelineInfo
        {
            VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            nullptr,
            0,
            2,
            stages,
            &vertexInput,
            &inputAssembly,
            nullptr,
            &viewportState,
            &rasterization,
            nullptr,
            &depthState,
            &blendState,
            &dynamicState,
            _pipelineLayout,
            _renderPass,
            0,
            VK_NULL_HANDLE,
            -1
        };
        TEZ_VK_CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr,
                                               &_pipelines[key]));
    }

    vkDestroyShaderModule(device, shaderModule, nullptr);
}

void RendererImpl::CreateFrameResources()
{
    const VkDevice device = _device->GetLogicalDevice();

    VkCommandPoolCreateInfo poolInfo
    {
        VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        nullptr,
        VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        _device->GetGraphicsQueueFamily()
    };
    TEZ_VK_CHECK(vkCreateCommandPool(device, &poolInfo, nullptr, &_commandPool));

    for (UInt32 i = 0; i < kInFlightFrames; ++i)
    {
        VkCommandBufferAllocateInfo allocateInfo
        {
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            nullptr,
            _commandPool,
            VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            1
        };
        TEZ_VK_CHECK(vkAllocateCommandBuffers(device, &allocateInfo, &_commandBuffers[i]));

        VkFenceCreateInfo fenceInfo
        {
            VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
            nullptr,
            VK_FENCE_CREATE_SIGNALED_BIT
        };
        TEZ_VK_CHECK(vkCreateFence(device, &fenceInfo, nullptr, &_frames[i].fence));

        VkSemaphoreCreateInfo semaphoreInfo
        {
            VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            nullptr
        };
        TEZ_VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &_frames[i].imageAvailable));
        TEZ_VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &_frames[i].renderFinished));
    }
}

void RendererImpl::DestroyAssetTables()
{
    const VkDevice device = _device ? _device->GetLogicalDevice() : VK_NULL_HANDLE;
    if (device == VK_NULL_HANDLE) return;

    for (MeshAsset& mesh : _meshes)
    {
        if (mesh.vertexBuffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, mesh.vertexBuffer, nullptr);
            vkFreeMemory(device, mesh.vertexMemory, nullptr);
        }
        if (mesh.indexBuffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, mesh.indexBuffer, nullptr);
            vkFreeMemory(device, mesh.indexMemory, nullptr);
        }
    }
    _meshes.clear();
    _materials.clear();
}

PipelineKey RendererImpl::PipelineKeyFor(RenderFlag flags) const
{
    UInt8 key = 0;
    if (Contains(flags, RenderFlag::Transparent)) key |= 2;
    if (Contains(flags, RenderFlag::DoubleSided)) key |= 1;
    return static_cast<PipelineKey>(key);
}

VkDeviceMemory RendererImpl::AllocateMemory(VkDeviceSize size, VkMemoryPropertyFlags properties)
{
    const VkDevice device = _device->GetLogicalDevice();

    VkDeviceMemory memory = VK_NULL_HANDLE;
    for (UInt32 i = 0; i < _memoryProperties.memoryTypeCount; ++i)
    {
        if ((_memoryProperties.memoryTypes[i].propertyFlags & properties) != properties) continue;

        VkMemoryAllocateInfo allocateInfo
        {
            VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            nullptr,
            size,
            i
        };
        if (vkAllocateMemory(device, &allocateInfo, nullptr, &memory) == VK_SUCCESS) break;
    }

    TEZ_HARD_ASSERT(memory != VK_NULL_HANDLE, "Render::RendererImpl: device memory allocation failed.");
    return memory;
}

VkResult RendererImpl::CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                    VkMemoryPropertyFlags properties, VkBuffer& outBuffer,
                                    VkDeviceMemory& outMemory)
{
    const VkDevice device = _device->GetLogicalDevice();

    VkBufferCreateInfo bufferInfo
    {
        VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        nullptr,
        0,
        size,
        usage,
        VK_SHARING_MODE_EXCLUSIVE,
        0,
        nullptr
    };
    if (vkCreateBuffer(device, &bufferInfo, nullptr, &outBuffer) != VK_SUCCESS)
        return VK_ERROR_INITIALIZATION_FAILED;

    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, outBuffer, &requirements);
    outMemory = AllocateMemory(requirements.size, properties);

    if (vkBindBufferMemory(device, outBuffer, outMemory, 0) != VK_SUCCESS)
    {
        vkDestroyBuffer(device, outBuffer, nullptr);
        outBuffer = VK_NULL_HANDLE;
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    return VK_SUCCESS;
}

} // namespace Tez::Render
