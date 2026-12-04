#pragma once

#include "axmol/rhi/RenderContext.h"
#include "axmol/rhi/DepthStencilState.h"
#include "axmol/rhi/webgpu/UtilsWGPU.h"
#include "axmol/rhi/webgpu/RenderPipelineWGPU.h"
#include "axmol/rhi/webgpu/BufferWGPU.h"
#include <vector>

namespace ax::rhi::wgpu
{
class DriverImpl;
class BufferImpl;
class RenderTargetImpl;

class RenderContextImpl : public RenderContext
{
public:
    explicit RenderContextImpl(DriverImpl* driver);
    ~RenderContextImpl() override;

    RenderTarget* getScreenRenderTarget() const override;
    bool updateSurface(SurfaceHandle surface, uint32_t width, uint32_t height) override;
    void setDepthStencilState(DepthStencilState* depthStencilState) override { _dsState = depthStencilState; }
    void setRenderPipeline(RenderPipeline* renderPipeline) override;
    bool beginFrame() override;
    void beginRenderPass(RenderTarget* renderTarget, const RenderPassDesc& desc) override;
    void updateDepthStencilState(const DepthStencilDesc& desc) override { _dsDesc = desc; }
    void updatePipelineState(const RenderTarget* rt, const PipelineDesc& desc, PrimitiveType primitiveType) override;
    void setViewport(int x, int y, unsigned int w, unsigned int h) override;
    void setCullMode(CullMode mode) override { _cullMode = mode; }
    void setWinding(Winding winding) override { _winding = winding; }
    void setVertexBuffer(Buffer* buffer) override { _vb = reinterpret_cast<BufferImpl*>(buffer); }
    void setIndexBuffer(Buffer* buffer) override { _ib = reinterpret_cast<BufferImpl*>(buffer); }
    void setInstanceBuffer(Buffer* buffer) override { _inst = reinterpret_cast<BufferImpl*>(buffer); }
    void drawArrays(std::size_t start, std::size_t count, bool wireframe = false) override;
    void drawArraysInstanced(std::size_t start, std::size_t count, int instanceCount, bool wireframe = false) override;
    void drawElements(IndexFormat indexType, std::size_t count, std::size_t offset, bool wireframe = false) override;
    void drawElementsInstanced(IndexFormat indexType, std::size_t count, std::size_t offset, int instanceCount, bool wireframe = false) override;
    void endRenderPass() override {}   // (kept open: the next pass into the same target without a clear continues it)
    void endFrame() override;
    void setScissorRect(bool enabled, float x, float y, float width, float height) override;
    void readPixels(RenderTarget* rt, bool preserveAxisHint, std::function<void(const PixelBufferDesc&)> callback) override;
    void setStencilReferenceValue(uint32_t value) override;

    void removeCachedPipelineObjects(Program* program);

private:
    void configureSurface();
    bool followCanvasSize();
    void ensureFrameTexture();
    void closePass();
    bool prepareDrawing();
    void applyDynamicState();
    void releaseFrameTexture();
    WGPUCommandBuffer uploadStaged();

    DriverImpl* _driver{nullptr};
    WGPUDevice _device{nullptr};
    WGPUQueue _queue{nullptr};

    // the canvas
    WGPUSurface _surface{nullptr};
    uint32_t _width{0}, _height{0};
    WGPUTextureFormat _surfaceFormat{WGPUTextureFormat_BGRA8Unorm};
    WGPUTexture _depthTex{nullptr};
    WGPUTextureView _depthView{nullptr};
    WGPUTexture _frameTex{nullptr};
    WGPUTextureView _frameView{nullptr};
    RenderTargetImpl* _screenRT{nullptr};

    // the frame
    bool _inFrame{false};
    WGPUCommandEncoder _encoder{nullptr};
    WGPURenderPassEncoder _pass{nullptr};
    RenderTarget* _passRT{nullptr};
    uint32_t _passW{0}, _passH{0};
    WGPUTextureFormat _passColorFormat{WGPUTextureFormat_Undefined};
    WGPUTextureFormat _passDepthFormat{WGPUTextureFormat_Undefined};

    // state
    DepthStencilState* _dsState{nullptr};
    DepthStencilDesc _dsDesc{};
    RenderPipelineImpl* _pipelines{nullptr};
    CullMode _cullMode{CullMode::NONE};
    Winding _winding{Winding::COUNTER_CLOCK_WISE};
    PrimitiveType _primitive{PrimitiveType::TRIANGLE};
    struct
    {
        int x, y;
        unsigned w, h;
    } _viewport{0, 0, 0, 0};
    struct
    {
        bool enabled;
        float x, y, w, h;
    } _scissor{false, 0, 0, 0, 0};
    bool _dynDirty{true};

    BufferImpl* _vb{nullptr};
    BufferImpl* _ib{nullptr};
    BufferImpl* _inst{nullptr};

    // what the open pass has bound
    WGPURenderPipeline _boundPipeline{nullptr};
    WGPUBindGroup _bound0{nullptr};
    WGPUBindGroup _bound1{nullptr};
    uint32_t _boundOffsets[8]{};
    uint32_t _boundOffsetCount{0};
    WGPUBuffer _boundVB{nullptr};
    WGPUBuffer _boundInst{nullptr};
    WGPUBuffer _boundIB{nullptr};
    WGPUIndexFormat _boundIBFormat{WGPUIndexFormat_Undefined};
    ProgramLayout* _curLayout{nullptr};
    WGPURenderPipeline _curPipeline{nullptr};

    // uniforms: the frame's blocks are staged on the CPU and written to their chunk once, right before the submit
    struct UniformChunk
    {
        WGPUBuffer buffer{nullptr};
        std::size_t capacity{0};
        std::vector<uint8_t> staging;
        std::size_t head{0};
    };
    std::vector<UniformChunk> _chunks;
    std::size_t _chunk{0};
    uint64_t _frameNo{0};
    uint32_t _uboAlign{256};

    // OpenDash: the frame's uploads through mapped staging buffers (uploadStaged), as Chrome's queue.writeBuffer costs ~2.2x
    // more. Each is mapped again (mapAsync) once the GPU is done with it.
    struct Staging
    {
        WGPUBuffer buffer{nullptr};
        std::size_t capacity{0};
        enum class State { Mapped, Used, Mapping } state{State::Mapped};   // (Used: copied from this frame)
    };
    std::vector<Staging*> _staging;
    std::vector<BufferImpl::PendingRange> _uploads;
    std::vector<uint32_t> _copyList;   // (uploadStaged's packed list for odStagedCopies)

    // a white texel for a program texture binding nothing is bound to
    WGPUTexture _whiteTex{nullptr};
    WGPUTextureView _whiteView{nullptr};
    WGPUSampler _whiteSampler{nullptr};
};
}  // namespace ax::rhi::wgpu
