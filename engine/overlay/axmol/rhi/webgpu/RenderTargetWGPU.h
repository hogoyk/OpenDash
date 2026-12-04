#pragma once

#include "axmol/rhi/RenderTarget.h"

namespace ax::rhi::wgpu
{
// Attachments only: the render pass is built by RenderContextImpl::beginRenderPass from the attached textures - for the
// screen target, from the canvas texture of the frame and the context's depth-stencil texture.
class RenderTargetImpl : public RenderTarget
{
public:
    explicit RenderTargetImpl(bool defaultRenderTarget) : RenderTarget(defaultRenderTarget) {}
    ~RenderTargetImpl() override = default;
};
}  // namespace ax::rhi::wgpu
