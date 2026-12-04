#pragma once

#include "axmol/rhi/DepthStencilState.h"

namespace ax::rhi::wgpu
{
// (the state is baked into the render pipelines - RenderPipelineImpl reads the descriptor)
class DepthStencilStateImpl : public DepthStencilState
{
public:
    DepthStencilStateImpl()           = default;
    ~DepthStencilStateImpl() override = default;
};
}  // namespace ax::rhi::wgpu
