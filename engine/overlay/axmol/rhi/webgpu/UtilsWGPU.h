/* OpenDash: WebGPU backend (rhi/webgpu) on emdawnwebgpu; clip y up, depth 0..1, origin top-left. Shaders are axslcc SPIR-V
   turned into WGSL (tools/axslc_wgsl.py): uniform blocks in group 0 (dynamic offsets), textures in group 1 at N, samplers at N + 16. */
#pragma once

#include "axmol/rhi/RHITypes.h"
#include <webgpu/webgpu.h>
#include <atomic>
#include <cstdint>

namespace ax::rhi::wgpu
{
inline constexpr uint32_t SAMPLER_BINDING_OFFSET = 16;   // (tools/axslc_wgsl.py)
inline constexpr uint32_t GROUP_UNIFORMS         = 0;
inline constexpr uint32_t GROUP_TEXTURES         = 1;

// Frames submitted and not yet finished on the GPU (RenderContextImpl::endFrame / onSubmittedWorkDone). WebGPU has no
// backpressure, so the wasm loop skips a frame at the limit instead of queueing frames without bound.
inline int g_framesInFlight                  = 0;
inline constexpr int MAX_GPU_FRAMES_IN_FLIGHT = 3;

// bumped when a texture view is replaced / destroyed: cached texture bind groups that may name it are dropped
inline std::atomic<uint64_t> g_bindEpoch{1};

inline WGPUStringView sv(const char* s)
{
    return WGPUStringView{s, WGPU_STRLEN};
}

struct UtilsWGPU
{
    // a format the GPU samples directly, or Undefined (axmol's Texture2D converts the 16-bit packed formats first)
    static WGPUTextureFormat toTextureFormat(PixelFormat pf);
    static uint32_t bytesPerPixel(PixelFormat pf);
    static bool isDepthStencil(PixelFormat pf) { return pf == PixelFormat::D24S8; }

    static WGPUVertexFormat toVertexFormat(VertexFormat f, bool normalized);
    static WGPUBlendFactor toBlendFactor(BlendFactor f);
    static WGPUBlendOperation toBlendOp(BlendOp op);
    static WGPUCompareFunction toCompare(CompareFunc f);
    static WGPUStencilOperation toStencilOp(StencilOp op);
    static WGPUAddressMode toAddressMode(SamplerAddressMode m);
    static WGPUPrimitiveTopology toTopology(PrimitiveType t);
    static WGPUColorWriteMask toWriteMask(ColorWriteMask m);
};
}  // namespace ax::rhi::wgpu
