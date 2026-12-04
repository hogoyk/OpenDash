#pragma once

#include "axmol/rhi/Program.h"

namespace ax::rhi::wgpu
{
class ProgramImpl : public Program
{
public:
    ProgramImpl(Data& vsData, Data& fsData);
    ~ProgramImpl() override;
};
}  // namespace ax::rhi::wgpu
