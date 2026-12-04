#include <cstdio>
#include "axmol/rhi/webgpu/RenderContextWGPU.h"
#include "axmol/rhi/webgpu/DriverWGPU.h"
#include "axmol/rhi/webgpu/BufferWGPU.h"
#include "axmol/rhi/webgpu/TextureWGPU.h"
#include "axmol/rhi/webgpu/RenderTargetWGPU.h"
#include "axmol/rhi/ProgramState.h"
#include "axmol/rhi/Program.h"
#include "axmol/renderer/PipelineDesc.h"
#include "axmol/base/Logging.h"
#include <emscripten.h>
#include <algorithm>
#include <cstring>

namespace ax::rhi::wgpu
{

// The canvas's drawing-buffer size, packed w << 16 | h. The surface must follow it and never set it: wgpuSurfaceConfigure
// writes its size into the canvas, and the engine's render size (other units after a devicePixelRatio change) shrinks it.
static uint32_t canvasSizePacked()
{
    // clang-format off
    return (uint32_t)EM_ASM_INT({
        var c = Module['canvas'];
        return c ? (((c.width & 0xffff) << 16) | (c.height & 0xffff)) : ((1 << 16) | 1);
    });
    // clang-format on
}

static constexpr std::size_t kChunkMin = 4 * 1024 * 1024;   // (a dense level's frame: ~2.5 MB of uniform blocks)

// OpenDash: hot calls without emdawnwebgpu's BigInt / ArrayBuffer allocations per call; OPENDASH_WGPU_GLUE = its calls.
// clang-format off
EM_JS(void, odSetVertexBuffer, (WGPURenderPassEncoder pass, int slot, WGPUBuffer buffer), {
    var o = WebGPU.Internals.jsObjects;
    o[pass >>> 0].setVertexBuffer(slot, o[buffer >>> 0]);
});
EM_JS(void, odSetIndexBuffer, (WGPURenderPassEncoder pass, WGPUBuffer buffer, int is32), {
    var o = WebGPU.Internals.jsObjects;
    o[pass >>> 0].setIndexBuffer(o[buffer >>> 0], is32 ? 'uint32' : 'uint16');
});
// list: count x {dst, dstOffset, src, size, at} (u32); false: the range could not be mapped, nothing was recorded
EM_JS(int, odStagedCopies, (WGPUBuffer staging, WGPUCommandEncoder encoder, size_t total, const uint32_t* list, int count), {
    var o = WebGPU.Internals.jsObjects, st = o[staging >>> 0], enc = o[encoder >>> 0], mapped;
    try { mapped = st.getMappedRange(0, total >>> 0); } catch (e) { return 0; }
    var to = new Uint8Array(mapped);
    if (typeof growMemViews == 'function') growMemViews();
    var h8 = HEAPU8, h32 = HEAPU32, p = list >>> 2;
    for (var i = 0; i < count; i++, p += 5)
    {
        var src = h32[p + 2], size = h32[p + 3], at = h32[p + 4];
        to.set(h8.subarray(src, src + size), at);
        enc.copyBufferToBuffer(st, at, o[h32[p]], h32[p + 1], size);
    }
    return 1;
});
// clang-format on
static bool useOwnGlue()
{
    static const bool own = std::getenv("OPENDASH_WGPU_GLUE") == nullptr;
    return own;
}
static void bindVertexBuffer(WGPURenderPassEncoder pass, int slot, WGPUBuffer buffer)
{
    if (useOwnGlue())
        odSetVertexBuffer(pass, slot, buffer);
    else
        wgpuRenderPassEncoderSetVertexBuffer(pass, slot, buffer, 0, WGPU_WHOLE_SIZE);
}
static void bindIndexBuffer(WGPURenderPassEncoder pass, WGPUBuffer buffer, WGPUIndexFormat format)
{
    if (useOwnGlue())
        odSetIndexBuffer(pass, buffer, format == WGPUIndexFormat_Uint32);
    else
        wgpuRenderPassEncoderSetIndexBuffer(pass, buffer, format, 0, WGPU_WHOLE_SIZE);
}

RenderContextImpl::RenderContextImpl(DriverImpl* driver) : _driver(driver)
{
    _device        = driver->getDevice();
    _queue         = driver->getQueue();
    _surfaceFormat = driver->getCanvasFormat();
    _uboAlign      = std::max<uint32_t>(16, driver->getLimits().minUniformBufferOffsetAlignment);

    WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas = WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
    canvas.selector                                      = sv("#canvas");
    WGPUSurfaceDescriptor sd                             = WGPU_SURFACE_DESCRIPTOR_INIT;
    sd.nextInChain                                       = &canvas.chain;
    _surface = wgpuInstanceCreateSurface(driver->getInstance(), &sd);

    const uint32_t cs = canvasSizePacked();
    _width            = std::max<uint32_t>(1, cs >> 16);
    _height           = std::max<uint32_t>(1, cs & 0xffff);
    configureSurface();

    _screenRT = new RenderTargetImpl(true);

    // the white texel
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size                  = {1, 1, 1};
    td.format                = WGPUTextureFormat_RGBA8Unorm;
    td.usage                 = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    _whiteTex                = wgpuDeviceCreateTexture(_device, &td);
    _whiteView               = wgpuTextureCreateView(_whiteTex, nullptr);
    const uint8_t white[4]   = {255, 255, 255, 255};
    WGPUTexelCopyTextureInfo dst  = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture                   = _whiteTex;
    WGPUTexelCopyBufferLayout lay = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    lay.bytesPerRow               = 4;
    lay.rowsPerImage              = 1;
    WGPUExtent3D one{1, 1, 1};
    wgpuQueueWriteTexture(_queue, &dst, white, 4, &lay, &one);
    WGPUSamplerDescriptor smp = WGPU_SAMPLER_DESCRIPTOR_INIT;
    _whiteSampler             = wgpuDeviceCreateSampler(_device, &smp);
}

RenderContextImpl::~RenderContextImpl()
{
    if (_driver && _driver->_context == this)
        _driver->_context = nullptr;   // (programs released after the renderer must not reach this context)
    releaseFrameTexture();
    for (Staging* st : _staging)
    {
        if (st->buffer && st->state != Staging::State::Mapping)
        {
            wgpuBufferDestroy(st->buffer);
            wgpuBufferRelease(st->buffer);
        }
        if (st->state != Staging::State::Mapping)
            delete st;   // (a pending map's callback still holds it: left)
    }
    for (auto& c : _chunks)
        if (c.buffer)
        {
            wgpuBufferDestroy(c.buffer);
            wgpuBufferRelease(c.buffer);
        }
    if (_depthView)
        wgpuTextureViewRelease(_depthView);
    if (_depthTex)
        wgpuTextureRelease(_depthTex);
    if (_whiteView)
        wgpuTextureViewRelease(_whiteView);
    if (_whiteTex)
        wgpuTextureRelease(_whiteTex);
    if (_whiteSampler)
        wgpuSamplerRelease(_whiteSampler);
    if (_surface)
        wgpuSurfaceRelease(_surface);
    AX_SAFE_RELEASE(_screenRT);
    AX_SAFE_RELEASE(_pipelines);
}

RenderTarget* RenderContextImpl::getScreenRenderTarget() const
{
    return _screenRT;
}

void RenderContextImpl::setRenderPipeline(RenderPipeline* renderPipeline)
{
    AX_SAFE_RETAIN(renderPipeline);
    AX_SAFE_RELEASE(_pipelines);
    _pipelines = static_cast<RenderPipelineImpl*>(renderPipeline);
}

void RenderContextImpl::configureSurface()
{
    WGPUSurfaceConfiguration sc = WGPU_SURFACE_CONFIGURATION_INIT;
    sc.device                   = _device;
    sc.format                   = _surfaceFormat;
    // (OpenDash: RenderAttachment only - nothing copies from the canvas, readPixels is not implemented here;
    // OPENDASH_WGPU_CANVAS_COPYSRC = the old usage)
    static const bool copySrc   = std::getenv("OPENDASH_WGPU_CANVAS_COPYSRC") != nullptr;
    sc.usage                    = copySrc ? WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc : WGPUTextureUsage_RenderAttachment;
    sc.width                   = std::max<uint32_t>(1, _width);
    sc.height                   = std::max<uint32_t>(1, _height);
    sc.alphaMode                = WGPUCompositeAlphaMode_Opaque;
    sc.presentMode              = WGPUPresentMode_Fifo;   // (the browser composites at the display's rate anyway)
    wgpuSurfaceConfigure(_surface, &sc);

    if (_depthView)
        wgpuTextureViewRelease(_depthView);
    if (_depthTex)
    {
        wgpuTextureDestroy(_depthTex);
        wgpuTextureRelease(_depthTex);
    }
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size                  = {sc.width, sc.height, 1};
    td.format                = WGPUTextureFormat_Depth24PlusStencil8;
    td.usage                 = WGPUTextureUsage_RenderAttachment;
    _depthTex                = wgpuDeviceCreateTexture(_device, &td);
    _depthView               = wgpuTextureCreateView(_depthTex, nullptr);
}

bool RenderContextImpl::updateSurface(SurfaceHandle /*surface*/, uint32_t /*width*/, uint32_t /*height*/)
{
    // (the size the engine passes is not the canvas's: follow the canvas - canvasSizePacked)
    followCanvasSize();
    return true;
}

bool RenderContextImpl::followCanvasSize()
{
    const uint32_t cs = canvasSizePacked();
    const uint32_t w = std::max<uint32_t>(1, cs >> 16), h = std::max<uint32_t>(1, cs & 0xffff);
    if (w == _width && h == _height)
        return false;
    _width  = w;
    _height = h;
    if (_pass)
        closePass();
    releaseFrameTexture();
    configureSurface();
    return true;
}

// (debug: AX_WGPU_DBG=1 - every 120 frames the draws / passes / surface state since the last line, to the console)
static bool odWgpuDbg()
{
    static const bool on = std::getenv("AX_WGPU_DBG") != nullptr;
    return on;
}
static unsigned s_dbgDraws = 0, s_dbgPasses = 0, s_dbgScreenPasses = 0, s_dbgNoView = 0, s_dbgStatus = 0, s_dbgSkipped = 0;

void RenderContextImpl::ensureFrameTexture()
{
    if (_frameView)
        return;
    followCanvasSize();   // (once per frame: a resize by GLFW / the page between frames)
    WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(_surface, &st);
    if (!st.texture || (st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
                        st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal))
    {
        if (st.texture)
            wgpuTextureRelease(st.texture);
        configureSurface();
        wgpuSurfaceGetCurrentTexture(_surface, &st);
    }
    _frameTex  = st.texture;
    _frameView = _frameTex ? wgpuTextureCreateView(_frameTex, nullptr) : nullptr;
    s_dbgStatus = (unsigned)st.status;
    if (!_frameView)
        s_dbgNoView++;
}

void RenderContextImpl::releaseFrameTexture()
{
    if (_frameView)
        wgpuTextureViewRelease(_frameView);
    if (_frameTex)
        wgpuTextureRelease(_frameTex);
    _frameView = nullptr;
    _frameTex  = nullptr;
}

bool RenderContextImpl::beginFrame()
{
    _encoder = wgpuDeviceCreateCommandEncoder(_device, nullptr);
    for (auto& c : _chunks)
        c.head = 0;
    _chunk   = 0;
    _frameNo++;
    _inFrame = true;
    return true;
}

void RenderContextImpl::closePass()
{
    if (!_pass)
        return;
    wgpuRenderPassEncoderEnd(_pass);
    wgpuRenderPassEncoderRelease(_pass);
    _pass   = nullptr;
    _passRT = nullptr;
}

void RenderContextImpl::beginRenderPass(RenderTarget* renderTarget, const RenderPassDesc& desc)
{
    if (!_inFrame)
        return;
    const auto clear = desc.flags.clear;
    if (_pass && renderTarget == _passRT && clear == TargetBufferFlags::NONE)
    {
        _currentRT = renderTarget;
        return;   // (the same target, nothing to clear: the commands continue the open pass)
    }
    closePass();
    _currentRT = renderTarget;
    s_dbgPasses++;
    if (renderTarget->isDefaultRenderTarget())
        s_dbgScreenPasses++;

    WGPURenderPassColorAttachment ca        = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    bool hasDepth                           = false;
    if (renderTarget->isDefaultRenderTarget())
    {
        ensureFrameTexture();
        ca.view          = _frameView;
        _passColorFormat = _surfaceFormat;
        _passW           = _width;
        _passH           = _height;
        da.view          = _depthView;
        _passDepthFormat = WGPUTextureFormat_Depth24PlusStencil8;
        hasDepth         = true;
    }
    else
    {
        auto color = renderTarget->_color.empty() ? nullptr : static_cast<TextureImpl*>(renderTarget->_color[0].texture);
        if (!color)
            return;
        ca.view          = color->view();
        _passColorFormat = color->format();
        _passW           = color->getDesc().width;
        _passH           = color->getDesc().height;
        if (auto depth = static_cast<TextureImpl*>(renderTarget->_depthStencil.texture))
        {
            da.view          = depth->view();
            _passDepthFormat = depth->format();
            hasDepth         = true;
        }
        else
            _passDepthFormat = WGPUTextureFormat_Undefined;
    }
    if (!ca.view)
        return;
    ca.loadOp     = bitmask::any(clear, TargetBufferFlags::COLOR0) ? WGPULoadOp_Clear : WGPULoadOp_Load;
    ca.storeOp    = WGPUStoreOp_Store;
    ca.clearValue = {desc.clearColorValue[0], desc.clearColorValue[1], desc.clearColorValue[2], desc.clearColorValue[3]};
    if (hasDepth)
    {
        da.depthLoadOp       = bitmask::any(clear, TargetBufferFlags::DEPTH) ? WGPULoadOp_Clear : WGPULoadOp_Load;
        da.depthStoreOp      = bitmask::any(desc.flags.discardEnd, TargetBufferFlags::DEPTH) ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        da.depthClearValue   = desc.clearDepthValue;
        da.stencilLoadOp     = bitmask::any(clear, TargetBufferFlags::STENCIL) ? WGPULoadOp_Clear : WGPULoadOp_Load;
        da.stencilStoreOp    = bitmask::any(desc.flags.discardEnd, TargetBufferFlags::STENCIL) ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        da.stencilClearValue = static_cast<uint32_t>(desc.clearStencilValue);
    }
    WGPURenderPassDescriptor rpd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rpd.colorAttachmentCount     = 1;
    rpd.colorAttachments         = &ca;
    rpd.depthStencilAttachment   = hasDepth ? &da : nullptr;
    _pass                        = wgpuCommandEncoderBeginRenderPass(_encoder, &rpd);
    _passRT                      = renderTarget;

    _boundPipeline    = nullptr;
    _bound0           = nullptr;
    _bound1           = nullptr;
    _boundOffsetCount = 0;
    _boundVB = _boundInst = _boundIB = nullptr;
    _dynDirty                        = true;
}

void RenderContextImpl::setViewport(int x, int y, unsigned int w, unsigned int h)
{
    if (w == 0 || h == 0)
        return;
    if (_viewport.x != x || _viewport.y != y || _viewport.w != w || _viewport.h != h)
    {
        _viewport = {x, y, w, h};
        _dynDirty = true;
    }
}

void RenderContextImpl::setScissorRect(bool enabled, float x, float y, float width, float height)
{
    if (_scissor.enabled != enabled || _scissor.x != x || _scissor.y != y || _scissor.w != width || _scissor.h != height)
    {
        _scissor  = {enabled, x, y, width, height};
        _dynDirty = true;
    }
}

void RenderContextImpl::setStencilReferenceValue(uint32_t value)
{
    if (value != _stencilReferenceValue)
    {
        _stencilReferenceValue = value;
        _dynDirty              = true;
    }
}

void RenderContextImpl::applyDynamicState()
{
    if (!_dynDirty || !_pass)
        return;
    _dynDirty = false;
    // (WebGPU: viewport and scissor inside the attachment)
    const float W = static_cast<float>(_passW), H = static_cast<float>(_passH);
    float vx = std::clamp(static_cast<float>(_viewport.x), 0.f, W);
    float vy = std::clamp(static_cast<float>(_viewport.y), 0.f, H);
    float vw = _viewport.w ? std::min(static_cast<float>(_viewport.w), W - vx) : W - vx;
    float vh = _viewport.h ? std::min(static_cast<float>(_viewport.h), H - vy) : H - vy;
    if (vw > 0.f && vh > 0.f)
        wgpuRenderPassEncoderSetViewport(_pass, vx, vy, vw, vh, 0.f, 1.f);
    uint32_t sx = 0, sy = 0, sw = _passW, sh = _passH;
    if (_scissor.enabled)
    {
        // (GL-style bottom-left rect -> top-left, as the D3D12 backend)
        const float l = std::clamp(_scissor.x, 0.f, W), r = std::clamp(_scissor.x + _scissor.w, 0.f, W);
        const float t = std::clamp(H - (_scissor.y + _scissor.h), 0.f, H), b = std::clamp(H - _scissor.y, 0.f, H);
        sx = static_cast<uint32_t>(std::min(l, r));
        sy = static_cast<uint32_t>(std::min(t, b));
        sw = static_cast<uint32_t>(std::max(l, r)) - sx;
        sh = static_cast<uint32_t>(std::max(t, b)) - sy;
    }
    wgpuRenderPassEncoderSetScissorRect(_pass, sx, sy, sw, sh);
    wgpuRenderPassEncoderSetStencilReference(_pass, _stencilReferenceValue);
}

void RenderContextImpl::updatePipelineState(const RenderTarget* rt, const PipelineDesc& desc, PrimitiveType primitiveType)
{
    RenderContext::updatePipelineState(rt, desc, primitiveType);
    _primitive = primitiveType;
    if (!_pass || !_pipelines)
    {
        _curPipeline = nullptr;
        return;
    }
    auto program = _programState->getProgram();
    _curLayout   = _pipelines->layoutFor(program);

    PipelineKey key{};
    key.progId      = _curLayout->progId;
    key.vlHash      = _vertexLayout->getHash() ^ (_vertexLayout->getStride() << 20) ^ (_vertexLayout->getInstanceStride() << 26);
    key.colorFormat = _passColorFormat;
    key.depthFormat = _passDepthFormat;
    key.topology    = UtilsWGPU::toTopology(primitiveType);
    key.cullMode    = _cullMode == CullMode::BACK ? WGPUCullMode_Back : _cullMode == CullMode::FRONT ? WGPUCullMode_Front : WGPUCullMode_None;
    // (axmol's winding is the GL one, clip space y up as here)
    key.frontFace = _winding == Winding::CLOCK_WISE ? WGPUFrontFace_CW : WGPUFrontFace_CCW;
    const auto& b = desc.blendDesc;
    key.blend[0]  = b.blendEnabled ? 1u : 0u;
    key.blend[1]  = UtilsWGPU::toWriteMask(b.writeMask);
    key.blend[2]  = UtilsWGPU::toBlendOp(b.rgbBlendOp);
    key.blend[3]  = UtilsWGPU::toBlendOp(b.alphaBlendOp);
    key.blend[4]  = UtilsWGPU::toBlendFactor(b.sourceRGBBlendFactor);
    key.blend[5]  = UtilsWGPU::toBlendFactor(b.destinationRGBBlendFactor);
    key.blend[6]  = UtilsWGPU::toBlendFactor(b.sourceAlphaBlendFactor);
    key.blend[7]  = UtilsWGPU::toBlendFactor(b.destinationAlphaBlendFactor);
    if (_passDepthFormat != WGPUTextureFormat_Undefined)
    {
        const auto& d = _dsDesc;
        key.depth[0]  = bitmask::any(d.flags, DepthStencilFlags::DEPTH_TEST) ? 1u : 0u;
        key.depth[1]  = key.depth[0] && bitmask::any(d.flags, DepthStencilFlags::DEPTH_WRITE) ? 1u : 0u;
        key.depth[2]  = UtilsWGPU::toCompare(d.depthCompareFunc);
        key.depth[3]  = bitmask::any(d.flags, DepthStencilFlags::STENCIL_TEST) ? 1u : 0u;
        if (key.depth[3])
        {
            const auto& f = d.frontFaceStencil;
            const auto& k = d.backFaceStencil;
            key.depth[4]  = UtilsWGPU::toStencilOp(f.stencilFailureOp);
            key.depth[5]  = UtilsWGPU::toStencilOp(f.depthFailureOp);
            key.depth[6]  = UtilsWGPU::toStencilOp(f.depthStencilPassOp);
            key.depth[7]  = UtilsWGPU::toCompare(f.stencilCompareFunc) | ((f.readMask & 0xff) << 8) | ((f.writeMask & 0xff) << 16);
            key.depth[8]  = UtilsWGPU::toStencilOp(k.stencilFailureOp);
            key.depth[9]  = UtilsWGPU::toStencilOp(k.depthFailureOp);
            key.depth[10] = UtilsWGPU::toStencilOp(k.depthStencilPassOp);
            key.depth[11] = UtilsWGPU::toCompare(k.stencilCompareFunc);
        }
    }
    _curPipeline = _pipelines->pipelineFor(key, program, _vertexLayout, _curLayout);
}

static unsigned s_dbgNoPass = 0, s_dbgNoPipe = 0, s_dbgNoLayout = 0, s_dbgNoPS = 0;
bool RenderContextImpl::prepareDrawing()
{
    if (!_pass || !_curPipeline || !_curLayout || !_programState)
    {
        s_dbgNoPass += !_pass;
        s_dbgNoPipe += !_curPipeline;
        s_dbgNoLayout += !_curLayout;
        s_dbgNoPS += !_programState;
        return false;
    }
    applyDynamicState();
    if (_curPipeline != _boundPipeline)
    {
        wgpuRenderPassEncoderSetPipeline(_pass, _curPipeline);
        _boundPipeline = _curPipeline;
    }

    for (auto& cb : _programState->getCallbackUniforms())
        cb.second(_programState, cb.first);

    // group 0: the uniform blocks into this frame's chunk, dynamic offsets in binding order
    ProgramLayout* pl = _curLayout;
    uint32_t offsets[8];
    const uint32_t nUbo = static_cast<uint32_t>(std::min<std::size_t>(pl->ubos.size(), 8));
    if (nUbo)
    {
        auto& cpu           = _programState->getUniformBuffer();
        const uint32_t used = _programState->odUsedUniformBytes;
        std::size_t need    = 0;
        for (uint32_t i = 0; i < nUbo; i++)
            need += (pl->ubos[i].size + _uboAlign - 1) / _uboAlign * _uboAlign;
        if (_chunk < _chunks.size() && _chunks[_chunk].head + need > _chunks[_chunk].capacity)
            _chunk++;
        if (_chunk >= _chunks.size())
        {
            UniformChunk c;
            c.capacity               = std::max(kChunkMin, need);
            WGPUBufferDescriptor bd  = WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size                  = c.capacity;
            bd.usage                 = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
            c.buffer                 = wgpuDeviceCreateBuffer(_device, &bd);
            c.staging.resize(c.capacity);
            _chunks.push_back(std::move(c));
        }
        // a block equal to its last upload this frame reuses that offset. OpenDash: the head advances by the bytes a draw USES
        // (odUsedUniformBytes) but the binding spans the whole block (bindSize; `need` keeps it in the chunk); OPENDASH_WGPU_FULLUBO = old stride.
        static const bool fullStride = std::getenv("OPENDASH_WGPU_FULLUBO") != nullptr;
        auto stride = [&](uint32_t size, uint32_t n) {
            return ((fullStride ? size : n) + _uboAlign - 1) / _uboAlign * _uboAlign;
        };
        const bool prev = pl->lastFrame == _frameNo;
        UniformChunk& c = _chunks[_chunk];
        bool allSame    = prev;
        for (uint32_t i = 0; i < nUbo; i++)
        {
            const auto& u      = pl->ubos[i];
            const uint32_t n   = used && used < u.size ? used : u.size;
            const bool valid   = !cpu.empty() && u.cpuOffset + u.size <= cpu.size();
            const uint8_t* src = valid ? cpu.data() + u.cpuOffset : nullptr;
            if (prev && src && std::memcmp(_chunks[pl->lastChunk].staging.data() + pl->lastOffsets[i], src, n) == 0)
            {
                offsets[i] = pl->lastOffsets[i];
                continue;
            }
            allSame    = false;
            offsets[i] = static_cast<uint32_t>(c.head);
            if (src)
                std::memcpy(c.staging.data() + c.head, src, n);
            c.head += stride(u.size, n);
        }
        // (the offsets index ONE buffer: a mix of the old chunk and this one is re-uploaded whole into this one)
        if (!allSame && prev && pl->lastChunk != _chunk)
        {
            for (uint32_t i = 0; i < nUbo; i++)
                if (offsets[i] == pl->lastOffsets[i])
                {
                    const auto& u    = pl->ubos[i];
                    const uint32_t n = used && used < u.size ? used : u.size;
                    std::memcpy(c.staging.data() + c.head, _chunks[pl->lastChunk].staging.data() + pl->lastOffsets[i], n);
                    offsets[i] = static_cast<uint32_t>(c.head);
                    c.head += stride(u.size, n);
                }
        }
        const std::size_t useChunk = allSame ? pl->lastChunk : _chunk;
        WGPUBuffer buf             = _chunks[useChunk].buffer;
        pl->lastFrame              = _frameNo;
        pl->lastChunk              = useChunk;
        std::memcpy(pl->lastOffsets, offsets, nUbo * 4);
        WGPUBindGroup g0 = nullptr;
        if (pl->lastBuffer == buf && pl->lastGroup0)
            g0 = pl->lastGroup0;
        else
        {
            auto it = pl->uboGroups.find(buf);
            if (it != pl->uboGroups.end())
                g0 = it->second;
            else
            {
                WGPUBindGroupEntry e[8];
                for (uint32_t i = 0; i < nUbo; i++)
                {
                    e[i]         = WGPU_BIND_GROUP_ENTRY_INIT;
                    e[i].binding = pl->ubos[i].binding;
                    e[i].buffer  = buf;
                    e[i].offset  = 0;
                    e[i].size    = pl->ubos[i].bindSize;   // (the chunk stride rounds to _uboAlign >= 256, so it fits)
                }
                WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
                bd.layout                  = pl->groups[0];
                bd.entryCount              = nUbo;
                bd.entries                 = e;
                g0                         = wgpuDeviceCreateBindGroup(_device, &bd);
                pl->uboGroups.emplace(buf, g0);
            }
            pl->lastBuffer = buf;
            pl->lastGroup0 = g0;
        }
        if (g0 != _bound0 || _boundOffsetCount != nUbo || std::memcmp(offsets, _boundOffsets, nUbo * 4) != 0)
        {
            wgpuRenderPassEncoderSetBindGroup(_pass, GROUP_UNIFORMS, g0, nUbo, offsets);
            _bound0           = g0;
            _boundOffsetCount = nUbo;
            std::memcpy(_boundOffsets, offsets, nUbo * 4);
        }
    }
    else if (_bound0 != reinterpret_cast<WGPUBindGroup>(pl))
    {
        // (an empty group 0 layout: an empty bind group)
        auto it = pl->uboGroups.find(nullptr);
        WGPUBindGroup g0;
        if (it != pl->uboGroups.end())
            g0 = it->second;
        else
        {
            WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            bd.layout                  = pl->groups[0];
            g0                         = wgpuDeviceCreateBindGroup(_device, &bd);
            pl->uboGroups.emplace(nullptr, g0);
        }
        wgpuRenderPassEncoderSetBindGroup(_pass, GROUP_UNIFORMS, g0, 0, nullptr);
        _bound0           = g0;
        _boundOffsetCount = 0;
    }

    // group 1: textures + samplers, cached per set of views
    if (!pl->texs.empty())
    {
        const uint64_t epoch = g_bindEpoch.load(std::memory_order_relaxed);
        if (pl->texEpoch != epoch)
        {
            for (auto& [k, g] : pl->texGroups)
                wgpuBindGroupRelease(g);
            pl->texGroups.clear();
            pl->texEpoch   = epoch;
            pl->lastGroup1 = nullptr;
            _bound1      = nullptr;
        }
        auto& sets = _programState->getTextureBindingSets();
        ProgramLayout::TexKey key;
        WGPUTextureView views[4];
        WGPUSampler samplers[4];
        const uint32_t nTex = static_cast<uint32_t>(std::min<std::size_t>(pl->texs.size(), 4));
        for (uint32_t i = 0; i < nTex; i++)
        {
            TextureImpl* t = nullptr;
            auto it        = sets.find(static_cast<int>(pl->texs[i].binding));
            if (it != sets.end() && !it->second.texs.empty())
                t = static_cast<TextureImpl*>(it->second.texs[0]);
            views[i]          = t && t->view() ? t->view() : _whiteView;
            samplers[i]       = t && t->sampler() ? t->sampler() : _whiteSampler;
            key.v[key.n++]    = t ? t->uid() : 0;
            key.v[key.n++]    = reinterpret_cast<uint64_t>(samplers[i]);
        }
        WGPUBindGroup g1 = nullptr;
        auto it          = pl->texGroups.end();
        if (pl->lastGroup1 && pl->lastTexKey == key)
            g1 = pl->lastGroup1;
        else if ((it = pl->texGroups.find(key)) != pl->texGroups.end())
            g1 = it->second;
        else
        {
            WGPUBindGroupEntry e[8];
            for (uint32_t i = 0; i < nTex; i++)
            {
                e[2 * i]                 = WGPU_BIND_GROUP_ENTRY_INIT;
                e[2 * i].binding         = pl->texs[i].binding;
                e[2 * i].textureView     = views[i];
                e[2 * i + 1]             = WGPU_BIND_GROUP_ENTRY_INIT;
                e[2 * i + 1].binding     = pl->texs[i].binding + SAMPLER_BINDING_OFFSET;
                e[2 * i + 1].sampler     = samplers[i];
            }
            WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            bd.layout                  = pl->groups[1];
            bd.entryCount              = nTex * 2;
            bd.entries                 = e;
            g1                         = wgpuDeviceCreateBindGroup(_device, &bd);
            pl->texGroups.emplace(key, g1);
        }
        pl->lastTexKey = key;
        pl->lastGroup1 = g1;
        if (g1 != _bound1)
        {
            wgpuRenderPassEncoderSetBindGroup(_pass, GROUP_TEXTURES, g1, 0, nullptr);
            _bound1 = g1;
        }
    }

    // vertex buffers
    if (_vb && _vb->internalHandle() != _boundVB)
    {
        _boundVB = _vb->internalHandle();
        bindVertexBuffer(_pass, 0, _boundVB);
    }
    return true;
}

void RenderContextImpl::drawArrays(std::size_t start, std::size_t count, bool)
{
    if (!prepareDrawing())
        return;
    wgpuRenderPassEncoderDraw(_pass, static_cast<uint32_t>(count), 1, static_cast<uint32_t>(start), 0);
}

void RenderContextImpl::drawArraysInstanced(std::size_t start, std::size_t count, int instanceCount, bool)
{
    if (!prepareDrawing())
        return;
    if (_inst && _inst->internalHandle() != _boundInst)
    {
        _boundInst = _inst->internalHandle();
        bindVertexBuffer(_pass, 1, _boundInst);
    }
    wgpuRenderPassEncoderDraw(_pass, static_cast<uint32_t>(count), static_cast<uint32_t>(instanceCount),
                              static_cast<uint32_t>(start), 0);
}

void RenderContextImpl::drawElements(IndexFormat indexType, std::size_t count, std::size_t offset, bool)
{
    if (!prepareDrawing() || !_ib)
    {
        s_dbgSkipped++;
        return;
    }
    s_dbgDraws++;
    const WGPUIndexFormat f = indexType == IndexFormat::U_SHORT ? WGPUIndexFormat_Uint16 : WGPUIndexFormat_Uint32;
    if (_ib->internalHandle() != _boundIB || f != _boundIBFormat)
    {
        _boundIB       = _ib->internalHandle();
        _boundIBFormat = f;
        bindIndexBuffer(_pass, _boundIB, f);
    }
    const uint32_t first = static_cast<uint32_t>(offset / (indexType == IndexFormat::U_SHORT ? 2u : 4u));
    wgpuRenderPassEncoderDrawIndexed(_pass, static_cast<uint32_t>(count), 1, first, 0, 0);
}

void RenderContextImpl::drawElementsInstanced(IndexFormat indexType, std::size_t count, std::size_t offset, int instanceCount, bool)
{
    if (!prepareDrawing() || !_ib)
        return;
    if (_inst && _inst->internalHandle() != _boundInst)
    {
        _boundInst = _inst->internalHandle();
        bindVertexBuffer(_pass, 1, _boundInst);
    }
    const WGPUIndexFormat f = indexType == IndexFormat::U_SHORT ? WGPUIndexFormat_Uint16 : WGPUIndexFormat_Uint32;
    if (_ib->internalHandle() != _boundIB || f != _boundIBFormat)
    {
        _boundIB       = _ib->internalHandle();
        _boundIBFormat = f;
        bindIndexBuffer(_pass, _boundIB, f);
    }
    const uint32_t first = static_cast<uint32_t>(offset / (indexType == IndexFormat::U_SHORT ? 2u : 4u));
    wgpuRenderPassEncoderDrawIndexed(_pass, static_cast<uint32_t>(count), static_cast<uint32_t>(instanceCount), first, 0, 0);
}

// The frame's writes go into ONE mapped staging buffer, copied by a command buffer submitted ahead of the frame's (writeBuffer's
// queue order); little to upload or no free staging buffer: writeBuffer. OPENDASH_WGPU_WRITEBUFFER = writeBuffer always.
WGPUCommandBuffer RenderContextImpl::uploadStaged()
{
    static const bool off = std::getenv("OPENDASH_WGPU_WRITEBUFFER") != nullptr;
    constexpr std::size_t kMinStaged = 64 * 1024;   // (below: writeBuffer - a few small calls)
    constexpr std::size_t kMaxStaging = 6;           // (frames in flight + margin)
    _uploads.clear();
    BufferImpl::takePending(_uploads);
    for (std::size_t i = 0; i <= _chunk && i < _chunks.size(); i++)
        if (_chunks[i].head)
        {
            _uploads.push_back({_chunks[i].buffer, 0, _chunks[i].staging.data(), _chunks[i].head});
            g_odUpCalls.fetch_add(1, std::memory_order_relaxed);
            g_odUpBytes.fetch_add(static_cast<int64_t>(_chunks[i].head), std::memory_order_relaxed);
        }
    std::size_t total = 0;
    for (auto& u : _uploads)
        total += (u.size + 7) & ~std::size_t(7);   // (sizes are multiples of 4; getMappedRange offsets must be of 8)
    Staging* st = nullptr;
    if (!off && total >= kMinStaged)
    {
        for (Staging* s : _staging)
            if (s->state == Staging::State::Mapped && s->buffer && s->capacity >= total)
            {
                st = s;
                break;
            }
        if (!st)
        {
            // (a mapped one too small, or none: replaced / added while the ring has room)
            Staging* slot = nullptr;
            for (Staging* s : _staging)
                if (s->state == Staging::State::Mapped)
                {
                    slot = s;
                    break;
                }
            if (!slot && _staging.size() < kMaxStaging)
                slot = _staging.emplace_back(new Staging());
            if (slot)
            {
                if (slot->buffer)
                {
                    wgpuBufferDestroy(slot->buffer);
                    wgpuBufferRelease(slot->buffer);
                }
                WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
                slot->capacity          = std::max<std::size_t>(2 * 1024 * 1024, (total + total / 2 + 0xFFFF) & ~std::size_t(0xFFFF));
                bd.size                 = slot->capacity;
                bd.usage                = WGPUBufferUsage_MapWrite | WGPUBufferUsage_CopySrc;
                bd.mappedAtCreation     = true;
                slot->buffer            = wgpuDeviceCreateBuffer(_device, &bd);
                slot->state             = Staging::State::Mapped;
                st                      = slot->buffer ? slot : nullptr;
            }
        }
    }
    if (!st)
    {
        for (auto& u : _uploads)
            wgpuQueueWriteBuffer(_queue, u.dst, u.offset, u.src, u.size);
        return nullptr;
    }
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(_device, nullptr);
    std::size_t at         = 0;
    if (useOwnGlue())
    {
        _copyList.clear();
        _copyList.reserve(_uploads.size() * 5);
        for (auto& u : _uploads)
        {
            _copyList.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(u.dst)));
            _copyList.push_back(static_cast<uint32_t>(u.offset));
            _copyList.push_back(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(u.src)));
            _copyList.push_back(static_cast<uint32_t>(u.size));
            _copyList.push_back(static_cast<uint32_t>(at));
            at += (u.size + 7) & ~std::size_t(7);
        }
        if (!odStagedCopies(st->buffer, enc, total, _copyList.data(), static_cast<int>(_uploads.size())))
            for (auto& u : _uploads)
                wgpuQueueWriteBuffer(_queue, u.dst, u.offset, u.src, u.size);
    }
    else
        for (auto& u : _uploads)
        {
            wgpuBufferWriteMappedRange(st->buffer, at, u.src, u.size);
            wgpuCommandEncoderCopyBufferToBuffer(enc, st->buffer, at, u.dst, u.offset, u.size);
            at += (u.size + 7) & ~std::size_t(7);
        }
    wgpuBufferUnmap(st->buffer);
    st->state            = Staging::State::Used;
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuCommandEncoderRelease(enc);
    return cb;
}

void RenderContextImpl::endFrame()
{
    if (!_inFrame)
        return;
    if (odWgpuDbg() && _frameNo % 120 == 0)
    {
        printf("wgpu dbg: frame %u - per 120 frames: draws %u skipped %u, passes %u (screen %u), no frame view %u; surface status %u, "
               "size %ux%u, viewport %d %d %u %u, pass open %d\n",
               (unsigned)_frameNo, s_dbgDraws, s_dbgSkipped, s_dbgPasses, s_dbgScreenPasses, s_dbgNoView, s_dbgStatus, (unsigned)_width,
               (unsigned)_height, _viewport.x, _viewport.y, _viewport.w, _viewport.h, _pass ? 1 : 0);
        printf("wgpu dbg: draws refused - no pass %u, no pipeline %u, no layout %u, no program state %u\n", s_dbgNoPass, s_dbgNoPipe,
               s_dbgNoLayout, s_dbgNoPS);
        s_dbgDraws = s_dbgPasses = s_dbgScreenPasses = s_dbgNoView = s_dbgSkipped = 0;
        s_dbgNoPass = s_dbgNoPipe = s_dbgNoLayout = s_dbgNoPS = 0;
    }
    closePass();
    // the frame's buffer writes and uniform blocks, then the commands that read them
    WGPUCommandBuffer up = uploadStaged();
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(_encoder, nullptr);
    WGPUCommandBuffer cbs[2] = {up, cb};
    wgpuQueueSubmit(_queue, up ? 2 : 1, up ? cbs : cbs + 1);
    if (up)
        wgpuCommandBufferRelease(up);
    wgpuCommandBufferRelease(cb);
    // (the staging buffer copied from: mapped again once the GPU has read it)
    for (Staging* st : _staging)
        if (st->state == Staging::State::Used)
        {
            st->state                    = Staging::State::Mapping;
            WGPUBufferMapCallbackInfo ci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
            ci.mode                      = WGPUCallbackMode_AllowSpontaneous;
            ci.userdata1                 = st;
            ci.callback                  = [](WGPUMapAsyncStatus status, WGPUStringView, void* u1, void*) {
                auto* s = static_cast<Staging*>(u1);
                if (status == WGPUMapAsyncStatus_Success)
                    s->state = Staging::State::Mapped;
                else if (s->buffer)
                {
                    // (destroyed / device lost: dropped - uploadStaged makes a new one when it needs one)
                    wgpuBufferRelease(s->buffer);
                    s->buffer   = nullptr;
                    s->capacity = 0;
                    s->state    = Staging::State::Mapped;
                }
            };
            wgpuBufferMapAsync(st->buffer, WGPUMapMode_Write, 0, st->capacity, ci);
        }
    WGPUQueueWorkDoneCallbackInfo done = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    done.mode                          = WGPUCallbackMode_AllowSpontaneous;
    done.callback                      = [](WGPUQueueWorkDoneStatus, WGPUStringView, void*, void*) {
        if (g_framesInFlight > 0)
            g_framesInFlight--;
    };
    g_framesInFlight++;
    wgpuQueueOnSubmittedWorkDone(_queue, done);
    wgpuCommandEncoderRelease(_encoder);
    _encoder = nullptr;
    releaseFrameTexture();   // (the browser presents the canvas texture when this task returns)
    _inFrame = false;
}

void RenderContextImpl::readPixels(RenderTarget* /*rt*/, bool /*preserveAxisHint*/, std::function<void(const PixelBufferDesc&)> callback)
{
    // (screen / render texture read-back is not used on the web: asynchronous map in WebGPU - not implemented)
    if (callback)
        callback(PixelBufferDesc{});
}

void RenderContextImpl::removeCachedPipelineObjects(Program* program)
{
    _boundPipeline = nullptr;
    _curPipeline   = nullptr;
    _curLayout     = nullptr;
    _bound0 = _bound1 = nullptr;
    if (_pipelines)
        _pipelines->removeCachedObjects(program);
}

}  // namespace ax::rhi::wgpu
