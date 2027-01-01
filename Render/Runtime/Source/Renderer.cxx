#include <Tez/Core/Assert.hxx>
#include <Tez/Core/Log.hxx>
#include <Tez/Render/Renderer.hxx>
#include <Tez/Render/RendererImpl.hxx>
#include <memory>

namespace Tez::Render
{

Renderer::Renderer() = default;

Renderer::Renderer(VkSurfaceKHR surface)
    : _surface(surface)
{
}

Renderer::~Renderer()
{
    Shutdown();
}

Bool Renderer::CreateInstance()
{
    TEZ_HARD_ASSERT(_impl == nullptr, "Render::Renderer::CreateInstance may only be called once.");
    _impl = std::make_unique<RendererImpl>();
    return _impl->CreateInstance();
}

VkInstance Renderer::GetInstance() const
{
    return _impl != nullptr ? _impl->GetInstance() : VK_NULL_HANDLE;
}

void Renderer::BindSurface(VkSurfaceKHR surface)
{
    _surface = surface;
    if (_impl != nullptr) _impl->BindSurface(surface);
}

void Renderer::SetWindowExtent(Vec2u extent)
{
    if (_impl != nullptr) _impl->SetWindowExtent(extent);
}

Bool Renderer::Initialize()
{
    if (_impl == nullptr)
        _impl = std::make_unique<RendererImpl>(_surface);
    return _impl->Initialize();
}

void Renderer::RenderFrame()
{
    if (_impl == nullptr || _impl->IsDeviceLost()) return;
    _impl->RenderFrame(_frameScene);
}

void Renderer::EndPresentation()
{
    if (_impl != nullptr) _impl->EndPresentation();
}

void Renderer::Shutdown()
{
    if (_impl == nullptr) return;
    _impl->Shutdown();
    _impl.reset();
}

Vec2u Renderer::GetFrameExtent() const
{
    return _impl != nullptr ? _impl->GetFrameExtent() : Vec2u(0, 0);
}

Bool Renderer::IsDeviceLost() const
{
    return _impl != nullptr && _impl->IsDeviceLost();
}

AssetId Renderer::CreateMesh(const MeshData& data)
{
    return _impl != nullptr ? _impl->CreateMesh(data) : kInvalidAssetId;
}

AssetId Renderer::CreateMaterial(const MaterialData& data)
{
    return _impl != nullptr ? _impl->CreateMaterial(data) : kInvalidAssetId;
}

} // namespace Tez::Render
