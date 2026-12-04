#pragma once

#include "axmol/rhi/ShaderModule.h"
#include "axmol/rhi/webgpu/UtilsWGPU.h"

namespace ax::rhi::wgpu
{
class DriverImpl;

// the SPIR-V target of the axslc chunk, whose code tools/axslc_wgsl.py replaced with WGSL text (its reflection - set 0
// uniform blocks, set 1 textures - is the Vulkan one, which the WGSL keeps)
class ShaderModuleImpl : public ShaderModule
{
public:
    ShaderModuleImpl(DriverImpl* driver, ShaderStage stage, Data& chunk);
    ~ShaderModuleImpl() override;

    WGPUShaderModule internalHandle() const { return _module; }

private:
    WGPUShaderModule _module{nullptr};
};
}  // namespace ax::rhi::wgpu
