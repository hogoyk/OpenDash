#include "axmol/rhi/webgpu/DriverWGPU.h"
#include "axmol/rhi/webgpu/RenderContextWGPU.h"
#include "axmol/rhi/webgpu/BufferWGPU.h"
#include "axmol/rhi/webgpu/TextureWGPU.h"
#include "axmol/rhi/webgpu/ShaderModuleWGPU.h"
#include "axmol/rhi/webgpu/ProgramWGPU.h"
#include "axmol/rhi/webgpu/DepthStencilStateWGPU.h"
#include "axmol/rhi/webgpu/RenderTargetWGPU.h"
#include "axmol/rhi/webgpu/RenderPipelineWGPU.h"
#include "axmol/rhi/DriverFactory.h"
#include "axmol/base/Logging.h"
#include <emscripten.h>

namespace ax::rhi
{
std::unique_ptr<DriverBase> WebGPUDriverFactory::create()
{
    return std::make_unique<wgpu::DriverImpl>();
}
}  // namespace ax::rhi

namespace ax::rhi::wgpu
{

DriverImpl::~DriverImpl()
{
    if (_queue)
        wgpuQueueRelease(_queue);
    if (_device)
        wgpuDeviceRelease(_device);
    if (_instance)
        wgpuInstanceRelease(_instance);
}

bool DriverImpl::init()
{
    // clang-format off
    const int have = EM_ASM_INT({ return Module['preinitializedWebGPUDevice'] ? 1 : 0; });
    // clang-format on
    if (!have)
    {
        AXLOGI("WebGPU: no device from the page (no navigator.gpu, or ?gpu=gl) - WebGL");
        return false;
    }
    _instance = wgpuCreateInstance(nullptr);
    _device   = emscripten_webgpu_get_device();
    if (!_device)
        return false;
    _queue  = wgpuDeviceGetQueue(_device);
    _limits = WGPU_LIMITS_INIT;
    wgpuDeviceGetLimits(_device, &_limits);
    // clang-format off
    const int bgra = EM_ASM_INT({ return navigator.gpu.getPreferredCanvasFormat() === 'bgra8unorm' ? 1 : 0; });
    // clang-format on
    _canvasFormat = bgra ? WGPUTextureFormat_BGRA8Unorm : WGPUTextureFormat_RGBA8Unorm;

    _caps.maxAttributes     = static_cast<int>(_limits.maxVertexAttributes);
    _caps.maxTextureSize    = static_cast<int>(_limits.maxTextureDimension2D);
    _caps.maxTextureUnits   = static_cast<int>(_limits.maxSampledTexturesPerShaderStage);
    _caps.maxSamplesAllowed = 4;
    AXLOGI("WebGPU: device ready, max texture {}, canvas format {}", _caps.maxTextureSize, bgra ? "bgra8unorm" : "rgba8unorm");
    return true;
}

RenderContext* DriverImpl::createRenderContext(SurfaceHandle /*surface*/)
{
    _context = new RenderContextImpl(this);
    return _context;
}

Buffer* DriverImpl::createBuffer(std::size_t size, BufferType type, BufferUsage usage, const void* initial)
{
    return new BufferImpl(this, size, type, usage, initial);
}

Texture* DriverImpl::createTexture(const TextureDesc& descriptor, std::optional<Color> /*clearColorHint*/)
{
    return new TextureImpl(this, descriptor);
}

RenderTarget* DriverImpl::createRenderTarget(Texture* colorAttachment, Texture* depthStencilAttachment)
{
    auto rt = new RenderTargetImpl(false);
    rt->setColorTexture(colorAttachment, 0, 0);
    rt->setDepthStencilTexture(depthStencilAttachment, 0);
    return rt;
}

DepthStencilState* DriverImpl::createDepthStencilState()
{
    return new DepthStencilStateImpl();
}

RenderPipeline* DriverImpl::createRenderPipeline()
{
    return new RenderPipelineImpl(this);
}

Program* DriverImpl::createProgram(Data vsData, Data fsData)
{
    return new ProgramImpl(vsData, fsData);
}

ShaderModule* DriverImpl::createShaderModule(ShaderStage stage, Data& chunk)
{
    return new ShaderModuleImpl(this, stage, chunk);
}

SamplerHandle DriverImpl::createSampler(const SamplerDesc& desc)
{
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.addressModeU          = UtilsWGPU::toAddressMode(desc.sAddressMode);
    sd.addressModeV          = UtilsWGPU::toAddressMode(desc.tAddressMode);
    sd.addressModeW          = UtilsWGPU::toAddressMode(desc.wAddressMode);
    sd.magFilter    = desc.magFilter == SamplerFilter::MAG_NEAREST ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
    sd.minFilter    = desc.minFilter == SamplerFilter::MIN_NEAREST ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
    sd.mipmapFilter = desc.mipFilter == SamplerFilter::MIP_LINEAR ? WGPUMipmapFilterMode_Linear : WGPUMipmapFilterMode_Nearest;
    sd.lodMinClamp  = 0.f;
    sd.lodMaxClamp  = 32.f;
    if (desc.minFilter == SamplerFilter::MIN_ANISOTROPIC && desc.anisotropy > 0)
    {
        sd.minFilter = sd.magFilter = WGPUFilterMode_Linear;
        sd.mipmapFilter             = WGPUMipmapFilterMode_Linear;
        sd.maxAnisotropy            = static_cast<uint16_t>(desc.anisotropy + 1);
    }
    return SamplerHandle{static_cast<void*>(wgpuDeviceCreateSampler(_device, &sd))};
}

void DriverImpl::destroySampler(SamplerHandle& h)
{
    if (h.ptr)
        wgpuSamplerRelease(static_cast<WGPUSampler>(h.ptr));
    h = nullptr;
}

bool DriverImpl::checkForFeatureSupported(FeatureType /*feature*/)
{
    return false;   // (no compressed formats / packed depth extensions are used on the web)
}

void DriverImpl::removeCachedPipelineObjects(Program* program)
{
    if (_context)
        _context->removeCachedPipelineObjects(program);
}

}  // namespace ax::rhi::wgpu
