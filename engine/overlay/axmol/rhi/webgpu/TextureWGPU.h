#pragma once

#include "axmol/rhi/Texture.h"
#include "axmol/rhi/webgpu/UtilsWGPU.h"

namespace ax::rhi::wgpu
{
class DriverImpl;

class TextureImpl : public rhi::Texture
{
public:
    TextureImpl(DriverImpl* driver, const TextureDesc& desc);
    ~TextureImpl() override;

    void updateData(const void* data, int width, int height, int level, int layerIndex = 0) override;
    void updateCompressedData(const void* data, int width, int height, std::size_t dataSize, int level, int layerIndex = 0) override;
    void updateSubData(int xoffset, int yoffset, int width, int height, int level, const void* data, int layerIndex = 0) override;
    void updateCompressedSubData(int xoffset,
                                 int yoffset,
                                 int width,
                                 int height,
                                 std::size_t dataSize,
                                 int level,
                                 const void* data,
                                 int layerIndex = 0) override;
    void updateFaceData(TextureCubeFace side, const void* data) override;
    void updateSamplerDesc(const SamplerDesc& sampler) override;
    void updateTextureDesc(const TextureDesc& desc) override;

    WGPUTexture internalHandle() const { return _texture; }
    WGPUTextureView view() const { return _view; }
    WGPUSampler sampler() const { return _sampler; }
    WGPUTextureFormat format() const { return _format; }
    const TextureDesc& getDesc() const { return _desc; }
    // unique per created GPU texture (bind group cache keys never alias a texture made at a freed address)
    uint64_t uid() const { return _uid; }

private:
    void create();
    void destroy();

    DriverImpl* _driver{nullptr};
    WGPUTexture _texture{nullptr};
    WGPUTextureView _view{nullptr};
    WGPUSampler _sampler{nullptr};   // (SamplerCache's, not owned)
    WGPUTextureFormat _format{WGPUTextureFormat_Undefined};
    uint64_t _uid{0};
};
}  // namespace ax::rhi::wgpu
