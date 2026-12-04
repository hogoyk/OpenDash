#include "axmol/rhi/webgpu/ShaderModuleWGPU.h"
#include "axmol/rhi/webgpu/DriverWGPU.h"
#include "axmol/base/Logging.h"
#include <string>

namespace ax::rhi::wgpu
{

ShaderModuleImpl::ShaderModuleImpl(DriverImpl* driver, ShaderStage stage, Data& chunk) : ShaderModule(stage, chunk)
{
    if (_codeSpan.empty())
    {
        AXLOGE("WebGPU: shader without code");
        return;
    }
    // (the WGSL text carries a terminating NUL; a SPIR-V payload here means the build step did not convert it)
    std::string code(reinterpret_cast<const char*>(_codeSpan.data()), _codeSpan.size());
    while (!code.empty() && code.back() == '\0')
        code.pop_back();
    if (code.size() >= 4 && static_cast<uint8_t>(code[0]) == 0x03 && static_cast<uint8_t>(code[1]) == 0x02)
    {
        AXLOGE("WebGPU: shader still SPIR-V (tools/axslc_wgsl.py did not convert it)");
        return;
    }
    WGPUShaderSourceWGSL wgsl     = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl.code                     = WGPUStringView{code.data(), code.size()};
    WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    sd.nextInChain                = &wgsl.chain;
    _module                       = wgpuDeviceCreateShaderModule(driver->getDevice(), &sd);
}

ShaderModuleImpl::~ShaderModuleImpl()
{
    if (_module)
        wgpuShaderModuleRelease(_module);
}

}  // namespace ax::rhi::wgpu
