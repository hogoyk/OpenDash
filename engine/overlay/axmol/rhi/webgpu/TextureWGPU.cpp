#include "axmol/rhi/webgpu/TextureWGPU.h"
#include "axmol/rhi/webgpu/DriverWGPU.h"
#include "axmol/rhi/SamplerCache.h"
#include "axmol/base/Logging.h"
#include <algorithm>

namespace ax::rhi::wgpu
{

static uint64_t nextTextureUid()
{
    static uint64_t s_uid = 0;
    return ++s_uid;
}

TextureImpl::TextureImpl(DriverImpl* driver, const TextureDesc& desc) : _driver(driver)
{
    updateTextureDesc(desc);
}

TextureImpl::~TextureImpl()
{
    destroy();
}

void TextureImpl::destroy()
{
    if (_view)
    {
        wgpuTextureViewRelease(_view);
        _view = nullptr;
    }
    if (_texture)
    {
        wgpuTextureDestroy(_texture);
        wgpuTextureRelease(_texture);
        _texture = nullptr;
    }
    g_bindEpoch.fetch_add(1, std::memory_order_relaxed);
}

void TextureImpl::create()
{
    destroy();
    _format = UtilsWGPU::toTextureFormat(_desc.pixelFormat);
    if (_format == WGPUTextureFormat_Undefined)
    {
        AXLOGW("WebGPU: unsupported pixel format {} - treated as RGBA8", (int)_desc.pixelFormat);
        _format = WGPUTextureFormat_RGBA8Unorm;
    }
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.dimension             = WGPUTextureDimension_2D;
    td.size.width            = std::max<uint32_t>(1, _desc.width);
    td.size.height           = std::max<uint32_t>(1, _desc.height);
    td.size.depthOrArrayLayers = _desc.textureType == TextureType::TEXTURE_CUBE ? 6 : std::max<uint32_t>(1, _desc.arraySize);
    td.format                = _format;
    td.mipLevelCount         = 1;   // (no GPU mip generation in core WebGPU; a 2D game draws level 0)
    td.sampleCount           = 1;
    td.usage = WGPUTextureUsage_CopyDst | WGPUTextureUsage_CopySrc;
    if (UtilsWGPU::isDepthStencil(_desc.pixelFormat))
        td.usage = WGPUTextureUsage_RenderAttachment;
    else
    {
        td.usage |= WGPUTextureUsage_TextureBinding;
        if (_desc.textureUsage == TextureUsage::RENDER_TARGET)
            td.usage |= WGPUTextureUsage_RenderAttachment;
    }
    _texture = wgpuDeviceCreateTexture(_driver->getDevice(), &td);

    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format                    = _format;
    vd.dimension       = _desc.textureType == TextureType::TEXTURE_CUBE ? WGPUTextureViewDimension_Cube : WGPUTextureViewDimension_2D;
    vd.baseMipLevel    = 0;
    vd.mipLevelCount   = 1;
    vd.baseArrayLayer  = 0;
    vd.arrayLayerCount = _desc.textureType == TextureType::TEXTURE_CUBE ? 6 : 1;
    vd.aspect          = WGPUTextureAspect_All;
    _view              = wgpuTextureCreateView(_texture, &vd);
    _uid               = nextTextureUid();
}

void TextureImpl::updateTextureDesc(const TextureDesc& desc)
{
    const bool same = _texture && desc.width == _desc.width && desc.height == _desc.height &&
                      desc.pixelFormat == _desc.pixelFormat && desc.textureType == _desc.textureType &&
                      desc.textureUsage == _desc.textureUsage;
    Texture::updateTextureDesc(desc);
    if (!same)
        create();
    updateSamplerDesc(desc.samplerDesc);
}

void TextureImpl::updateSamplerDesc(const SamplerDesc& sampler)
{
    _desc.samplerDesc = sampler;
    auto h            = SamplerCache::getInstance()->getSampler(sampler);
    auto s            = static_cast<WGPUSampler>(h.ptr);
    if (s != _sampler)
    {
        _sampler = s;
        g_bindEpoch.fetch_add(1, std::memory_order_relaxed);   // (bind groups name the sampler too)
    }
}

void TextureImpl::updateData(const void* data, int width, int height, int level, int layerIndex)
{
    if ((uint32_t)width != _desc.width || (uint32_t)height != _desc.height)
    {
        TextureDesc d = _desc;
        d.width       = static_cast<uint16_t>(width);
        d.height      = static_cast<uint16_t>(height);
        updateTextureDesc(d);
    }
    updateSubData(0, 0, width, height, level, data, layerIndex);
}

void TextureImpl::updateSubData(int xoffset, int yoffset, int width, int height, int level, const void* data, int layerIndex)
{
    if (!_texture || !data || level != 0 || width <= 0 || height <= 0 || UtilsWGPU::isDepthStencil(_desc.pixelFormat))
        return;
    const uint32_t bpp           = UtilsWGPU::bytesPerPixel(_desc.pixelFormat);
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture                  = _texture;
    dst.mipLevel                 = 0;
    dst.origin                   = {static_cast<uint32_t>(xoffset), static_cast<uint32_t>(yoffset), static_cast<uint32_t>(layerIndex)};
    dst.aspect                   = WGPUTextureAspect_All;
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.offset                    = 0;
    layout.bytesPerRow               = static_cast<uint32_t>(width) * bpp;
    layout.rowsPerImage              = static_cast<uint32_t>(height);
    WGPUExtent3D size{static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    wgpuQueueWriteTexture(_driver->getQueue(), &dst, data, static_cast<size_t>(width) * height * bpp, &layout, &size);
}

void TextureImpl::updateCompressedData(const void*, int, int, std::size_t, int, int)
{
    AXLOGW("WebGPU: compressed textures are not supported");
}

void TextureImpl::updateCompressedSubData(int, int, int, int, std::size_t, int, const void*, int)
{
    AXLOGW("WebGPU: compressed textures are not supported");
}

void TextureImpl::updateFaceData(TextureCubeFace side, const void* data)
{
    updateSubData(0, 0, _desc.width, _desc.height, 0, data, static_cast<int>(side));
}

}  // namespace ax::rhi::wgpu
