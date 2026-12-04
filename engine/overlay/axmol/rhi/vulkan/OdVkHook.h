#pragma once
// OpenDash: raw Vulkan access for OpenDash's own GPU passes (compute before the frame's first render pass, raw draws
// inside it). Valid only while the Vulkan backend records a frame (the render thread when it records).
#include <glad/vulkan.h>
#include <cstdint>

namespace ax::odvk
{
struct Ctx
{
    VkDevice dev             = VK_NULL_HANDLE;
    VkPhysicalDevice phys    = VK_NULL_HANDLE;
    uint32_t queueFamily     = 0;
    VkCommandBuffer cmd      = VK_NULL_HANDLE;   // the frame's command buffer
    VkRenderPass pass        = VK_NULL_HANDLE;   // the render pass open now (rawDraw), else null
    int frameIndex           = 0;                // which of framesInFlight slots this frame uses
    int framesInFlight       = 0;
    uint64_t fenceValue      = 0;                // this frame's fence value (completedFence() >= it: the GPU is done with it)
    uint32_t width = 0, height = 0;              // the open pass's target size
};
// called on the recording thread right after the frame's command buffer began, before any render pass (compute, copies)
extern void (*g_preFrame)(const Ctx& c);
// the backend's state for the recording thread now (cmd null: no frame being recorded)
Ctx current();
uint64_t completedFence();
// after raw commands inside a pass: the backend binds its pipeline, buffers and dynamic state again before its next draw
void forgetState();
}  // namespace ax::odvk
