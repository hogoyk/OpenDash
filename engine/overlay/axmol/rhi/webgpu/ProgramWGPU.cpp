#include "axmol/rhi/webgpu/ProgramWGPU.h"
#include "axmol/rhi/webgpu/DriverWGPU.h"
#include "axmol/rhi/DriverBase.h"
#include "axmol/rhi/DriverContext.h"

namespace ax::rhi::wgpu
{

ProgramImpl::ProgramImpl(Data& vsData, Data& fsData) : Program(vsData, fsData) {}

ProgramImpl::~ProgramImpl()
{
    if (auto d = static_cast<DriverImpl*>(DriverContext::currentDriver()))
        d->removeCachedPipelineObjects(this);
}

}  // namespace ax::rhi::wgpu
