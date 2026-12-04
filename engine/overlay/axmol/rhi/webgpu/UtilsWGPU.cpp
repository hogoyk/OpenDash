#include "axmol/rhi/webgpu/UtilsWGPU.h"

namespace ax::rhi::wgpu
{

WGPUTextureFormat UtilsWGPU::toTextureFormat(PixelFormat pf)
{
    switch (pf)
    {
    case PixelFormat::RGBA8:
        return WGPUTextureFormat_RGBA8Unorm;
    case PixelFormat::BGRA8:
        return WGPUTextureFormat_BGRA8Unorm;
    case PixelFormat::R8:
        return WGPUTextureFormat_R8Unorm;
    case PixelFormat::RG8:
        return WGPUTextureFormat_RG8Unorm;
    case PixelFormat::RGBA32F:
        return WGPUTextureFormat_RGBA32Float;
    case PixelFormat::D24S8:
        return WGPUTextureFormat_Depth24PlusStencil8;
    default:
        return WGPUTextureFormat_Undefined;
    }
}

uint32_t UtilsWGPU::bytesPerPixel(PixelFormat pf)
{
    switch (pf)
    {
    case PixelFormat::R8:
        return 1;
    case PixelFormat::RG8:
        return 2;
    case PixelFormat::RGBA32F:
        return 16;
    default:
        return 4;
    }
}

WGPUVertexFormat UtilsWGPU::toVertexFormat(VertexFormat f, bool normalized)
{
    switch (f)
    {
    case VertexFormat::FLOAT4:
    case VertexFormat::MAT4:
        return WGPUVertexFormat_Float32x4;
    case VertexFormat::FLOAT3:
        return WGPUVertexFormat_Float32x3;
    case VertexFormat::FLOAT2:
        return WGPUVertexFormat_Float32x2;
    case VertexFormat::FLOAT:
        return WGPUVertexFormat_Float32;
    case VertexFormat::INT4:
        return WGPUVertexFormat_Sint32x4;
    case VertexFormat::INT3:
        return WGPUVertexFormat_Sint32x3;
    case VertexFormat::INT2:
        return WGPUVertexFormat_Sint32x2;
    case VertexFormat::INT:
        return WGPUVertexFormat_Sint32;
    case VertexFormat::USHORT4:
        return normalized ? WGPUVertexFormat_Unorm16x4 : WGPUVertexFormat_Uint16x4;
    case VertexFormat::USHORT2:
        return normalized ? WGPUVertexFormat_Unorm16x2 : WGPUVertexFormat_Uint16x2;
    case VertexFormat::UBYTE4:
        return normalized ? WGPUVertexFormat_Unorm8x4 : WGPUVertexFormat_Uint8x4;
    default:
        return WGPUVertexFormat_Float32x4;
    }
}

WGPUBlendFactor UtilsWGPU::toBlendFactor(BlendFactor f)
{
    switch (f)
    {
    case BlendFactor::ZERO:
        return WGPUBlendFactor_Zero;
    case BlendFactor::ONE:
        return WGPUBlendFactor_One;
    case BlendFactor::SRC_COLOR:
        return WGPUBlendFactor_Src;
    case BlendFactor::ONE_MINUS_SRC_COLOR:
        return WGPUBlendFactor_OneMinusSrc;
    case BlendFactor::SRC_ALPHA:
        return WGPUBlendFactor_SrcAlpha;
    case BlendFactor::ONE_MINUS_SRC_ALPHA:
        return WGPUBlendFactor_OneMinusSrcAlpha;
    case BlendFactor::DST_COLOR:
        return WGPUBlendFactor_Dst;
    case BlendFactor::ONE_MINUS_DST_COLOR:
        return WGPUBlendFactor_OneMinusDst;
    case BlendFactor::DST_ALPHA:
        return WGPUBlendFactor_DstAlpha;
    case BlendFactor::ONE_MINUS_DST_ALPHA:
        return WGPUBlendFactor_OneMinusDstAlpha;
    case BlendFactor::SRC_ALPHA_SATURATE:
        return WGPUBlendFactor_SrcAlphaSaturated;
    case BlendFactor::CONSTANT_ALPHA:
    case BlendFactor::BLEND_COLOR:
        return WGPUBlendFactor_Constant;
    case BlendFactor::ONE_MINUS_CONSTANT_ALPHA:
        return WGPUBlendFactor_OneMinusConstant;
    default:
        return WGPUBlendFactor_One;
    }
}

WGPUBlendOperation UtilsWGPU::toBlendOp(BlendOp op)
{
    switch (op)
    {
    case BlendOp::SUBTRACT:
        return WGPUBlendOperation_Subtract;
    case BlendOp::REVERSE_SUBTRACT:
        return WGPUBlendOperation_ReverseSubtract;
    default:
        return WGPUBlendOperation_Add;
    }
}

WGPUCompareFunction UtilsWGPU::toCompare(CompareFunc f)
{
    switch (f)
    {
    case CompareFunc::NEVER:
        return WGPUCompareFunction_Never;
    case CompareFunc::LESS:
        return WGPUCompareFunction_Less;
    case CompareFunc::EQUAL:
        return WGPUCompareFunction_Equal;
    case CompareFunc::LESS_EQUAL:
        return WGPUCompareFunction_LessEqual;
    case CompareFunc::GREATER:
        return WGPUCompareFunction_Greater;
    case CompareFunc::NOT_EQUAL:
        return WGPUCompareFunction_NotEqual;
    case CompareFunc::GREATER_EQUAL:
        return WGPUCompareFunction_GreaterEqual;
    default:
        return WGPUCompareFunction_Always;
    }
}

WGPUStencilOperation UtilsWGPU::toStencilOp(StencilOp op)
{
    switch (op)
    {
    case StencilOp::ZERO:
        return WGPUStencilOperation_Zero;
    case StencilOp::REPLACE:
        return WGPUStencilOperation_Replace;
    case StencilOp::INVERT:
        return WGPUStencilOperation_Invert;
    case StencilOp::INCREMENT_WRAP:
        return WGPUStencilOperation_IncrementWrap;
    case StencilOp::DECREMENT_WRAP:
        return WGPUStencilOperation_DecrementWrap;
    default:
        return WGPUStencilOperation_Keep;
    }
}

WGPUAddressMode UtilsWGPU::toAddressMode(SamplerAddressMode m)
{
    switch (m)
    {
    case SamplerAddressMode::REPEAT:
        return WGPUAddressMode_Repeat;
    case SamplerAddressMode::MIRROR:
        return WGPUAddressMode_MirrorRepeat;
    default:
        return WGPUAddressMode_ClampToEdge;   // (WebGPU has no border colour)
    }
}

WGPUPrimitiveTopology UtilsWGPU::toTopology(PrimitiveType t)
{
    switch (t)
    {
    case PrimitiveType::POINT:
        return WGPUPrimitiveTopology_PointList;
    case PrimitiveType::LINE:
        return WGPUPrimitiveTopology_LineList;
    case PrimitiveType::LINE_LOOP:   // (no line loop in WebGPU: drawn as a strip)
    case PrimitiveType::LINE_STRIP:
        return WGPUPrimitiveTopology_LineStrip;
    case PrimitiveType::TRIANGLE_STRIP:
        return WGPUPrimitiveTopology_TriangleStrip;
    default:
        return WGPUPrimitiveTopology_TriangleList;
    }
}

WGPUColorWriteMask UtilsWGPU::toWriteMask(ColorWriteMask m)
{
    WGPUColorWriteMask out = WGPUColorWriteMask_None;
    if (bitmask::any(m, ColorWriteMask::RED))
        out |= WGPUColorWriteMask_Red;
    if (bitmask::any(m, ColorWriteMask::GREEN))
        out |= WGPUColorWriteMask_Green;
    if (bitmask::any(m, ColorWriteMask::BLUE))
        out |= WGPUColorWriteMask_Blue;
    if (bitmask::any(m, ColorWriteMask::ALPHA))
        out |= WGPUColorWriteMask_Alpha;
    return out;
}

}  // namespace ax::rhi::wgpu
