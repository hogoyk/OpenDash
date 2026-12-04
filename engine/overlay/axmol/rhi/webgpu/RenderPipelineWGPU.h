#pragma once

#include "axmol/rhi/RenderPipeline.h"
#include "axmol/rhi/DepthStencilState.h"
#include "axmol/rhi/webgpu/UtilsWGPU.h"
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace ax
{
struct PipelineDesc;
}

namespace ax::rhi
{
class Program;
class VertexLayout;
}  // namespace ax::rhi

namespace ax::rhi::wgpu
{
class DriverImpl;

// What a program binds, from its axslc reflection, and the bind groups made for it.
struct ProgramLayout
{
    struct Ubo
    {
        uint32_t binding, cpuOffset, size;
        uint32_t bindSize;   // size rounded up to 16: WGSL's struct size (roundUp(AlignOf, end)), e.g. a 520-byte block is 528
    };
    struct Tex
    {
        uint32_t binding;   // texture N, its sampler N + SAMPLER_BINDING_OFFSET
    };
    WGPUBindGroupLayout groups[2]{};
    WGPUPipelineLayout layout{nullptr};
    std::vector<Ubo> ubos;   // by binding (= the dynamic offsets' order)
    std::vector<Tex> texs;
    uint64_t progId{0};

    // group 0: one per uniform buffer chunk (RenderContextImpl), group 1: one per set of texture views + samplers
    std::unordered_map<WGPUBuffer, WGPUBindGroup> uboGroups;
    struct TexKey
    {
        uint64_t v[8]{};
        uint32_t n{0};
        bool operator==(const TexKey& o) const { return n == o.n && std::memcmp(v, o.v, n * sizeof(uint64_t)) == 0; }
    };
    struct TexKeyHash
    {
        size_t operator()(const TexKey& k) const noexcept
        {
            uint64_t h = 0x9E3779B97F4A7C15ull ^ k.n;
            for (uint32_t i = 0; i < k.n; i++)
                h = (h ^ k.v[i]) * 0xFF51AFD7ED558CCDull, h ^= h >> 32;
            return (size_t)h;
        }
    };
    std::unordered_map<TexKey, WGPUBindGroup, TexKeyHash> texGroups;
    uint64_t texEpoch{0};

    // the last upload of each block this frame (RenderContextImpl::prepareDrawing): same bytes = same dynamic offset
    uint64_t lastFrame{0};
    std::size_t lastChunk{0};
    uint32_t lastOffsets[8]{};
    WGPUBuffer lastBuffer{nullptr};
    WGPUBindGroup lastGroup0{nullptr};
    TexKey lastTexKey;
    WGPUBindGroup lastGroup1{nullptr};

    void releaseGroups();
    ~ProgramLayout();
};

// Everything a WebGPU render pipeline bakes (WebGPU has no dynamic blend / depth / cull / topology state).
struct PipelineKey
{
    uint64_t progId;
    uint32_t vlHash, colorFormat, depthFormat, topology, cullMode, frontFace;
    uint32_t blend[8];     // enabled, writeMask, ops, factors
    uint32_t depth[12];    // flags, compare, stencil front/back ops + compares, masks
    bool operator==(const PipelineKey& o) const { return std::memcmp(this, &o, sizeof(PipelineKey)) == 0; }
};
struct PipelineKeyHash
{
    size_t operator()(const PipelineKey& k) const noexcept
    {
        const auto* p = reinterpret_cast<const uint32_t*>(&k);
        uint64_t h    = 1469598103934665603ull;
        for (size_t i = 0; i < sizeof(PipelineKey) / 4; i++)
            h = (h ^ p[i]) * 1099511628211ull;
        return (size_t)h;
    }
};

class RenderPipelineImpl : public RenderPipeline
{
public:
    explicit RenderPipelineImpl(DriverImpl* driver) : _driver(driver) {}
    ~RenderPipelineImpl() override;

    ProgramLayout* layoutFor(Program* program);
    WGPURenderPipeline pipelineFor(const PipelineKey& key, Program* program, VertexLayout* vl, ProgramLayout* pl);
    void removeCachedObjects(Program* program);

private:
    DriverImpl* _driver{nullptr};
    std::unordered_map<uint64_t, std::unique_ptr<ProgramLayout>> _layouts;
    std::unordered_map<PipelineKey, WGPURenderPipeline, PipelineKeyHash> _pipelines;
};
}  // namespace ax::rhi::wgpu
