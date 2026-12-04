/* OpenDash: WebGPU driver (see UtilsWGPU.h). The page creates the device before the game starts
   (Module.preinitializedWebGPUDevice, shell_opendash.html), as adapters are async; no device = init() fails, WebGL is used. */
#pragma once

#include "axmol/rhi/DriverBase.h"
#include "axmol/rhi/webgpu/UtilsWGPU.h"
#include <string>

namespace ax::rhi::wgpu
{
class RenderContextImpl;

class DriverImpl : public DriverBase
{
    friend class RenderContextImpl;

public:
    DriverImpl() = default;
    ~DriverImpl() override;

    bool init() override;
    DriverType type() override { return DriverType::WebGPU; }

    RenderContext* createRenderContext(SurfaceHandle surface) override;
    Buffer* createBuffer(std::size_t size, BufferType type, BufferUsage usage, const void* initial) override;
    Texture* createTexture(const TextureDesc& descriptor, std::optional<Color> clearColorHint = std::nullopt) override;
    RenderTarget* createRenderTarget(Texture* colorAttachment, Texture* depthStencilAttachment) override;
    DepthStencilState* createDepthStencilState() override;
    RenderPipeline* createRenderPipeline() override;
    Program* createProgram(Data vsData, Data fsData) override;

    std::string getVendor() const override { return _vendor; }
    std::string getRenderer() const override { return _renderer; }
    std::string getVersion() const override { return "WebGPU"; }
    std::string getShaderVersion() const override { return "WGSL"; }
    bool checkForFeatureSupported(FeatureType feature) override;

    WGPUDevice getDevice() const { return _device; }
    WGPUQueue getQueue() const { return _queue; }
    WGPUInstance getInstance() const { return _instance; }
    const WGPULimits& getLimits() const { return _limits; }
    WGPUTextureFormat getCanvasFormat() const { return _canvasFormat; }

    // (the pipeline caches of a program going away - RenderPipelineImpl)
    void removeCachedPipelineObjects(Program* program);

    RenderContextImpl* currentContext() const { return _context; }

protected:
    ShaderModule* createShaderModule(ShaderStage stage, Data& chunk) override;
    SamplerHandle createSampler(const SamplerDesc& desc) override;
    void destroySampler(SamplerHandle& h) override;

private:
    WGPUInstance _instance{nullptr};
    WGPUDevice _device{nullptr};
    WGPUQueue _queue{nullptr};
    WGPULimits _limits{};
    WGPUTextureFormat _canvasFormat{WGPUTextureFormat_BGRA8Unorm};
    RenderContextImpl* _context{nullptr};
    std::string _vendor{"WebGPU"};
    std::string _renderer{"WebGPU"};
};
}  // namespace ax::rhi::wgpu
