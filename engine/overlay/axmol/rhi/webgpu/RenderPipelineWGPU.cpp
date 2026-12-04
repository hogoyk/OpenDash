#include "axmol/rhi/webgpu/RenderPipelineWGPU.h"
#include "axmol/rhi/webgpu/DriverWGPU.h"
#include "axmol/rhi/webgpu/ShaderModuleWGPU.h"
#include "axmol/rhi/Program.h"
#include "axmol/rhi/VertexLayout.h"
#include "axmol/base/Logging.h"
#include <algorithm>

namespace ax::rhi::wgpu
{

void ProgramLayout::releaseGroups()
{
    for (auto& [b, g] : uboGroups)
        wgpuBindGroupRelease(g);
    uboGroups.clear();
    for (auto& [k, g] : texGroups)
        wgpuBindGroupRelease(g);
    texGroups.clear();
}

ProgramLayout::~ProgramLayout()
{
    releaseGroups();
    if (layout)
        wgpuPipelineLayoutRelease(layout);
    for (auto& g : groups)
        if (g)
            wgpuBindGroupLayoutRelease(g);
}

RenderPipelineImpl::~RenderPipelineImpl()
{
    for (auto& [k, p] : _pipelines)
        wgpuRenderPipelineRelease(p);
}

ProgramLayout* RenderPipelineImpl::layoutFor(Program* program)
{
    const uint64_t id = program->getProgramId() ? program->getProgramId() : reinterpret_cast<uint64_t>(program);
    auto it           = _layouts.find(id);
    if (it != _layouts.end())
        return it->second.get();

    auto pl    = std::make_unique<ProgramLayout>();
    pl->progId = id;
    for (auto& ub : program->getActiveUniformBlockInfos())
        pl->ubos.push_back({static_cast<uint32_t>(ub.binding), ub.cpuOffset, ub.sizeBytes, (ub.sizeBytes + 15u) & ~15u});
    std::sort(pl->ubos.begin(), pl->ubos.end(), [](auto& a, auto& b) { return a.binding < b.binding; });
    for (auto& [name, info] : program->getActiveTextureInfos())
        if (info)
            pl->texs.push_back({static_cast<uint32_t>(info->location)});
    std::sort(pl->texs.begin(), pl->texs.end(), [](auto& a, auto& b) { return a.binding < b.binding; });

    const WGPUShaderStage vis = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    // group 0: the uniform blocks, dynamic offsets into the frame's uniform chunk
    std::vector<WGPUBindGroupLayoutEntry> e0;
    for (auto& u : pl->ubos)
    {
        WGPUBindGroupLayoutEntry e         = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e.binding                          = u.binding;
        e.visibility                       = vis;
        e.buffer.type                      = WGPUBufferBindingType_Uniform;
        e.buffer.hasDynamicOffset          = WGPU_TRUE;
        e.buffer.minBindingSize            = u.bindSize;
        e0.push_back(e);
    }
    WGPUBindGroupLayoutDescriptor d0 = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    d0.entryCount                    = e0.size();
    d0.entries                       = e0.data();
    pl->groups[0]                    = wgpuDeviceCreateBindGroupLayout(_driver->getDevice(), &d0);
    // group 1: texture N + sampler N + 16
    std::vector<WGPUBindGroupLayoutEntry> e1;
    for (auto& t : pl->texs)
    {
        WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e.binding                  = t.binding;
        e.visibility               = vis;
        e.texture.sampleType       = WGPUTextureSampleType_Float;
        e.texture.viewDimension    = WGPUTextureViewDimension_2D;
        e.texture.multisampled     = WGPU_FALSE;
        e1.push_back(e);
        WGPUBindGroupLayoutEntry s = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        s.binding                  = t.binding + SAMPLER_BINDING_OFFSET;
        s.visibility               = vis;
        s.sampler.type             = WGPUSamplerBindingType_Filtering;
        e1.push_back(s);
    }
    const uint32_t groupCount = pl->texs.empty() ? 1 : 2;
    if (groupCount == 2)
    {
        WGPUBindGroupLayoutDescriptor d1 = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        d1.entryCount                    = e1.size();
        d1.entries                       = e1.data();
        pl->groups[1]                    = wgpuDeviceCreateBindGroupLayout(_driver->getDevice(), &d1);
    }
    WGPUPipelineLayoutDescriptor ld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    ld.bindGroupLayoutCount         = groupCount;
    ld.bindGroupLayouts             = pl->groups;
    pl->layout                      = wgpuDeviceCreatePipelineLayout(_driver->getDevice(), &ld);

    auto* raw = pl.get();
    _layouts.emplace(id, std::move(pl));
    return raw;
}

WGPURenderPipeline RenderPipelineImpl::pipelineFor(const PipelineKey& key, Program* program, VertexLayout* vl, ProgramLayout* pl)
{
    auto it = _pipelines.find(key);
    if (it != _pipelines.end())
        return it->second;

    auto vs = static_cast<ShaderModuleImpl*>(program->getVSModule());
    auto fs = static_cast<ShaderModuleImpl*>(program->getFSModule());
    if (!vs || !fs || !vs->internalHandle() || !fs->internalHandle())
        return nullptr;

    // vertex buffers: 0 per vertex, 1 per instance
    std::vector<WGPUVertexAttribute> attrs[2];
    for (auto& b : vl->getBindings())
    {
        const int slot = b.instanceStepRate ? 1 : 0;
        const int n    = b.format == VertexFormat::MAT4 ? 4 : 1;
        for (int i = 0; i < n; i++)
        {
            WGPUVertexAttribute a = WGPU_VERTEX_ATTRIBUTE_INIT;
            a.format              = UtilsWGPU::toVertexFormat(b.format, b.needToBeNormallized);
            a.offset              = b.offset + (n > 1 ? sizeof(float) * 4 * i : 0);
            a.shaderLocation      = static_cast<uint32_t>(b.index + i);
            attrs[slot].push_back(a);
        }
    }
    WGPUVertexBufferLayout vbl[2] = {WGPU_VERTEX_BUFFER_LAYOUT_INIT, WGPU_VERTEX_BUFFER_LAYOUT_INIT};
    uint32_t vbCount              = 0;
    vbl[0].stepMode               = WGPUVertexStepMode_Vertex;
    vbl[0].arrayStride            = vl->getStride();
    vbl[0].attributeCount         = attrs[0].size();
    vbl[0].attributes             = attrs[0].data();
    vbCount                       = 1;
    if (!attrs[1].empty())
    {
        vbl[1].stepMode       = WGPUVertexStepMode_Instance;
        vbl[1].arrayStride    = vl->getInstanceStride();
        vbl[1].attributeCount = attrs[1].size();
        vbl[1].attributes     = attrs[1].data();
        vbCount               = 2;
    }

    WGPUBlendState blend      = WGPU_BLEND_STATE_INIT;
    blend.color.operation     = static_cast<WGPUBlendOperation>(key.blend[2]);
    blend.color.srcFactor     = static_cast<WGPUBlendFactor>(key.blend[4]);
    blend.color.dstFactor     = static_cast<WGPUBlendFactor>(key.blend[5]);
    blend.alpha.operation     = static_cast<WGPUBlendOperation>(key.blend[3]);
    blend.alpha.srcFactor     = static_cast<WGPUBlendFactor>(key.blend[6]);
    blend.alpha.dstFactor     = static_cast<WGPUBlendFactor>(key.blend[7]);
    WGPUColorTargetState ct   = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format                 = static_cast<WGPUTextureFormat>(key.colorFormat);
    ct.blend                  = key.blend[0] ? &blend : nullptr;
    ct.writeMask              = static_cast<WGPUColorWriteMask>(key.blend[1]);
    WGPUFragmentState frag    = WGPU_FRAGMENT_STATE_INIT;
    frag.module               = fs->internalHandle();
    frag.entryPoint           = sv("main");
    frag.targetCount          = 1;
    frag.targets              = &ct;

    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp.layout                       = pl->layout;
    rp.vertex.module                = vs->internalHandle();
    rp.vertex.entryPoint            = sv("main");
    rp.vertex.bufferCount           = vbCount;
    rp.vertex.buffers               = vbl;
    rp.primitive.topology           = static_cast<WGPUPrimitiveTopology>(key.topology);
    rp.primitive.cullMode           = static_cast<WGPUCullMode>(key.cullMode);
    rp.primitive.frontFace          = static_cast<WGPUFrontFace>(key.frontFace);
    rp.fragment                     = &frag;
    rp.multisample.count            = 1;

    WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
    if (key.depthFormat != WGPUTextureFormat_Undefined)
    {
        // key.depth: [0] depth test, [1] depth write, [2] compare, [3] stencil test,
        // front [4] fail [5] depth fail [6] pass [7] compare, back [8..11], read/write masks in blend-free slots below
        ds.format              = static_cast<WGPUTextureFormat>(key.depthFormat);
        ds.depthWriteEnabled   = key.depth[1] ? WGPUOptionalBool_True : WGPUOptionalBool_False;
        ds.depthCompare        = key.depth[0] ? static_cast<WGPUCompareFunction>(key.depth[2]) : WGPUCompareFunction_Always;
        if (key.depth[3])
        {
            ds.stencilFront.failOp      = static_cast<WGPUStencilOperation>(key.depth[4]);
            ds.stencilFront.depthFailOp = static_cast<WGPUStencilOperation>(key.depth[5]);
            ds.stencilFront.passOp      = static_cast<WGPUStencilOperation>(key.depth[6]);
            ds.stencilFront.compare     = static_cast<WGPUCompareFunction>(key.depth[7] & 0xff);
            ds.stencilBack.failOp       = static_cast<WGPUStencilOperation>(key.depth[8]);
            ds.stencilBack.depthFailOp  = static_cast<WGPUStencilOperation>(key.depth[9]);
            ds.stencilBack.passOp       = static_cast<WGPUStencilOperation>(key.depth[10]);
            ds.stencilBack.compare      = static_cast<WGPUCompareFunction>(key.depth[11] & 0xff);
            ds.stencilReadMask          = (key.depth[7] >> 8) & 0xff;
            ds.stencilWriteMask         = (key.depth[7] >> 16) & 0xff;
        }
        else
        {
            ds.stencilFront.compare = ds.stencilBack.compare = WGPUCompareFunction_Always;
            ds.stencilFront.failOp = ds.stencilFront.depthFailOp = ds.stencilFront.passOp = WGPUStencilOperation_Keep;
            ds.stencilBack.failOp = ds.stencilBack.depthFailOp = ds.stencilBack.passOp = WGPUStencilOperation_Keep;
            ds.stencilReadMask = ds.stencilWriteMask = 0;
        }
        rp.depthStencil = &ds;
    }

    WGPURenderPipeline p = wgpuDeviceCreateRenderPipeline(_driver->getDevice(), &rp);
    _pipelines.emplace(key, p);
    return p;
}

void RenderPipelineImpl::removeCachedObjects(Program* program)
{
    const uint64_t id = program->getProgramId() ? program->getProgramId() : reinterpret_cast<uint64_t>(program);
    for (auto it = _pipelines.begin(); it != _pipelines.end();)
    {
        if (it->first.progId == id)
        {
            wgpuRenderPipelineRelease(it->second);
            it = _pipelines.erase(it);
        }
        else
            ++it;
    }
    _layouts.erase(id);
}

}  // namespace ax::rhi::wgpu
