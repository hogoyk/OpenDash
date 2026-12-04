/****************************************************************************
 Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).

 https://axmol.dev/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/
#pragma once
#include "axmol/rhi/vulkan/OdVkHook.h"
#include "axmol/rhi/RenderContext.h"
#include "axmol/rhi/vulkan/RenderPipelineVK.h"
#include <glad/vulkan.h>
#include <vk_mem_alloc.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <deque>

extern double g_axGpuMsSum, g_axFenceWaitMsSum, g_axPresentMsSum, g_axDrainMsSum, g_axSubmitMsSum, g_axAcquireMsSum, g_axWorkerFenceMsSum;   // OpenDash: AX_VK_GPUTIME=1 (RenderContextVK.cpp)
extern unsigned long long g_axGpuFrames, g_axScreenPasses, g_axOffscreenPasses, g_axMergedPasses;

namespace ax::rhi::vk
{
class BufferImpl;
class DepthStencilStateImpl;
class RenderPipelineImpl;
class RenderTargetImpl;
class DriverImpl;
class SemaphorePool;

enum class DynamicStateBits : uint32_t
{
    None       = 0,
    Viewport   = 1 << 0,
    Scissor    = 1 << 1,
    StencilRef = 1 << 2,
};
AX_ENABLE_BITMASK_OPS(DynamicStateBits);

enum class ExtendedDynamicStateBits : uint32_t
{
    None              = 0,
    CullMode          = 1 << 0,
    FrontFace         = 1 << 1,
    PrimitiveTopology = 1 << 2,
};
AX_ENABLE_BITMASK_OPS(ExtendedDynamicStateBits);

struct GPUFence
{
    operator VkFence() const { return this->fenceHandle; }
    VkFence* operator&() throw() { return &this->fenceHandle; }

    VkFence fenceHandle{VK_NULL_HANDLE};
    uint64_t fenceValue{0};
};

class RenderContextImpl : public RenderContext
{
public:
    // OpenDash raw Vulkan hook (OdVkHook.h)
    ::ax::odvk::Ctx odvkCtx() const;
    void odvkForget();
    uint64_t odvkCompleted() const { return _completedFenceValue; }

    static constexpr DynamicStateBits PIPELINE_ALL_DYNAMIC_BITS =
        DynamicStateBits::Viewport | DynamicStateBits::Scissor | DynamicStateBits::StencilRef;

    static constexpr ExtendedDynamicStateBits PIPELINE_ALL_EXTENDED_DYNAMIC_BITS =
        ExtendedDynamicStateBits::CullMode | ExtendedDynamicStateBits::FrontFace |
        ExtendedDynamicStateBits::PrimitiveTopology;

public:
    // Maximum number of VkCommandBuffer handles managed simultaneously by VulkanCommands.
    //
    // This includes the "current" command buffer that is being written into, as well as any command
    // buffers that have been submitted but have not yet finished rendering. Note that Filament can
    // issue multiple commit calls in a single frame, and that we use a triple buffered swap chain on
    // some platforms.
    //
    // Heuristic: Triple Buffering (3) multiplied by maximum number of renderpasses (15).
    static constexpr int FVK_MAX_COMMAND_BUFFERS     = 3 * 15;
    static constexpr int IMAGE_READY_SEMAPHORE_COUNT = FVK_MAX_COMMAND_BUFFERS;

    static constexpr uint32_t VI_BINDING_INDEX            = 0;
    static constexpr uint32_t VI_INSTANCING_BINDING_INDEX = 1;

    static constexpr int VS_UBO_BINDING_INDEX = 0;
    static constexpr int FS_UBO_BINDING_INDEX = 1;

    RenderContextImpl(DriverImpl* driver, SurfaceHandle surface);
    ~RenderContextImpl() override;

    RenderTarget* getScreenRenderTarget() const override { return (RenderTarget*)_screenRT; }

    bool updateSurface(SurfaceHandle surface, uint32_t width, uint32_t height) override;

    void setDepthStencilState(DepthStencilState* depthStencilState) override;
    void setRenderPipeline(RenderPipeline* renderPipeline) override;

    bool beginFrame() override;
    void waitFrameLatency() override;
    bool pollFrameLatency() override;
    void beginRenderPass(RenderTarget* renderTarget, const RenderPassDesc& descriptor) override;
    void updateDepthStencilState(const DepthStencilDesc& descriptor) override;
    void updatePipelineState(const RenderTarget* rt, const PipelineDesc& descriptor, PrimitiveType) override;

    void setViewport(int x, int y, unsigned int w, unsigned int h) override;
    void setCullMode(CullMode mode) override;
    void setWinding(Winding winding) override;
    void setScissorRect(bool enabled, float x, float y, float width, float height) override;

    void setVertexBuffer(Buffer* buffer) override;
    void setIndexBuffer(Buffer* buffer) override;
    void setInstanceBuffer(Buffer* buffer) override;

    void drawArrays(std::size_t start, std::size_t count, bool wireframe) override;
    void drawArraysInstanced(std::size_t start, std::size_t count, int instanceCount, bool wireframe) override;
    void drawElements(IndexFormat indexType, std::size_t count, std::size_t offset, bool wireframe) override;
    void drawElementsInstanced(IndexFormat indexType,
                               std::size_t count,
                               std::size_t offset,
                               int instanceCount,
                               bool wireframe) override;

    void endRenderPass() override;
    void endFrame() override;

    void readPixels(RenderTarget* rt,
                    bool preserveAxisHint,
                    std::function<void(const PixelBufferDesc&)> callback) override;

    void setStencilReferenceValue(uint32_t value) override;

    void prepareDrawing();

    void removeCachedPipelineObjects(VkRenderPass key);
    void removeCachedPipelineObjects(Program* key);

    uint64_t getCompletedFenceValue() const override;

private:
    void recreateSwapchain();
    void createCommandBuffers();

    enum class SwapchainOp
    {
        Acquire,
        Present
    };
    bool handleSwapchainResult(VkResult result, SwapchainOp op, uint32_t prevSemaphoreIndex);

    void doReadPixels(RenderTarget* rt, bool preserveAxisHint, std::function<void(const PixelBufferDesc&)>& callback);

    void markDynamicStateDirty(DynamicStateBits bits) noexcept
    {
        auto&& apply = [this, bits]<std::size_t... _Idx>(std::index_sequence<_Idx...>) {
            (bitmask::set(_inFlightDynamicDirtyBits[_Idx], bits), ...);
        };
        apply(std::make_index_sequence<MAX_FRAMES_IN_FLIGHT>{});
    }

    void markExtendedDynamicStateDirty(ExtendedDynamicStateBits bits) noexcept;

    void applyPendingDynamicStates();

    DriverImpl* _driver{nullptr};
    VkSurfaceKHR _surface{VK_NULL_HANDLE};
    VkDevice _device{VK_NULL_HANDLE};

    VkQueue _graphicsQueue{VK_NULL_HANDLE};
    VkQueue _presentQueue{VK_NULL_HANDLE};

    VkSwapchainKHR _swapchain{VK_NULL_HANDLE};

    VkCommandPool _commandPool{VK_NULL_HANDLE};

    tlx::pod_vector<VkImage> _swapchainImages;

    uint32_t _imageIndex{0};
    int _frameIndex{0};

    std::array<DynamicStateBits, MAX_FRAMES_IN_FLIGHT> _inFlightDynamicDirtyBits{DynamicStateBits::None};
    std::array<ExtendedDynamicStateBits, MAX_FRAMES_IN_FLIGHT> _inFlightExtendedDynamicDirtyBits{
        ExtendedDynamicStateBits::None};
    std::array<VkCommandBuffer, MAX_FRAMES_IN_FLIGHT> _commandBuffers;
    std::array<GPUFence, MAX_FRAMES_IN_FLIGHT> _inFlightFences{};

    uint64_t _completedFenceValue{0};
    uint64_t _frameFenceValue{0};

    std::array<tlx::pod_vector<DescriptorState*>, MAX_FRAMES_IN_FLIGHT> _inFlightDescriptorStates;

    tlx::pod_vector<VkSemaphore> _presentCompleteSemaphores;
    tlx::pod_vector<VkSemaphore> _renderFinishedSemaphores;

    tlx::pod_vector<VkWriteDescriptorSet> _descriptorWritesPerFrame;
    tlx::pod_vector<VkDescriptorImageInfo> _descriptorImageInfosPerFrame;

    VkCommandBuffer _currentCmdBuffer{VK_NULL_HANDLE};  // weak pointer

    DepthStencilStateImpl* _depthStencilState{nullptr};
    RenderPipelineImpl* _renderPipeline{nullptr};
    BufferImpl* _vertexBuffer{nullptr};
    BufferImpl* _indexBuffer{nullptr};
    // (OpenDash) what this command buffer has bound: a draw with the same buffers does not bind them again
    VkBuffer _boundVB{VK_NULL_HANDLE}, _boundIB{VK_NULL_HANDLE};
    VkIndexType _boundIBType{VK_INDEX_TYPE_UINT16};
    bool _boundInstanced{false};
    BufferImpl* _instanceBuffer{nullptr};

    VkPipeline _boundPipeline{VK_NULL_HANDLE};

#pragma region Uniform ring buffer

    // Per-frame uniform ring buffer (persistently mapped)
    struct UniformRingBuffer
    {
        VkBuffer buffer{VK_NULL_HANDLE};
        VkDeviceMemory memory{VK_NULL_HANDLE};
        uint8_t* mapped{nullptr};  // persistently mapped host pointer
        std::size_t capacity{0};   // total bytes
        std::size_t writeHead{0};  // current write offset
        std::size_t align{256};    // device minUniformBufferOffsetAlignment (fallback 256)
        bool isCoherent{true};     // memory coherency hint
    };

    // Allocate an aligned slice in current frame ring
    struct UniformSlice
    {
        std::size_t offset{0};
        std::size_t size{0};
        uint8_t* cpuPtr{nullptr};
    };
    std::array<UniformRingBuffer, MAX_FRAMES_IN_FLIGHT> _uniformRings{};

    // Create ring buffers for all frames-in-flight
    void createUniformRingBuffers(std::size_t capacityBytes);
    // Destroy ring buffers
    void destroyUniformRingBuffers();
    // Reset current frame ring write head (after waiting its fence)
    void resetUniformRingForCurrentFrame();

    // (OpenDash: span = the bytes the bound range covers from the slice - kept inside the ring; the head advances by size)
    UniformSlice allocateUniformSlice(std::size_t size, std::size_t span = 0);

    // OpenDash uniform arena (ProgramState::odCachedBlock). Positions are virtual (physical = pos % size); a slice is reused
    // only less than kOdArenaSafety behind the head, and written below the oldest in-flight frame's start + kOdArenaSafety.
    static constexpr uint64_t kOdArenaSize = 64ull << 20, kOdArenaSafety = 32ull << 20;
    VkBuffer _odArenaBuf       = VK_NULL_HANDLE;
    VkDeviceMemory _odArenaMem = VK_NULL_HANDLE;
    uint8_t* _odArenaMap       = nullptr;
    uint64_t _odArenaHead      = 0;
    std::array<uint64_t, MAX_FRAMES_IN_FLIGHT> _odArenaFrameStart{};
    bool _odArenaFailed = false;
    bool odArenaReady();
#pragma endregion

    std::vector<std::function<void()>> _postFrameOps;

    // OpenDash: vkQueuePresentKHR on a worker thread, overlapping the next frame's logic; drained before the next acquire so
    // the swapchain is never used by two threads at once. AX_VK_SYNC_PRESENT=1 = inline.
    bool _asyncPresent{false};
    std::thread _presentThread;
    std::mutex _presentMutex;
    std::condition_variable _presentCv;
    bool _presentPending{false};
    std::atomic<bool> _presentPendingA{false}, _presentQuitA{false};   // (lock-free mirrors for the spin waits)
    bool _presentSpin{false};
    bool _presentQuit{false};
    struct PresentJob
    {
        VkCommandBuffer cmd{VK_NULL_HANDLE};
        VkSemaphore waitSem{VK_NULL_HANDLE}, signalSem{VK_NULL_HANDLE}, nextSem{VK_NULL_HANDLE};
        VkFence fence{VK_NULL_HANDLE}, nextFence{VK_NULL_HANDLE};
        uint32_t image{0};
        int slot{0};
        uint64_t presentId{0}, frame{0};   // OpenDash: the present id (0 = none) and the Director frame (latency probe)
    } _presentJob;
    bool _offscreen{false};   // frames render into per-slot images; the worker acquires, copies, presents
    struct OffscreenImage
    {
        VkImage image{VK_NULL_HANDLE};
        VmaAllocation alloc{VK_NULL_HANDLE};
        VkDeviceMemory mem{VK_NULL_HANDLE};   // (DXGI present: the imported D3D11 texture's memory, no VMA allocation)
    };
    // OpenDash: DXGI present (Windows, DriverImpl::hasDxgiInterop): the slot images are D3D11 shared textures (keyed mutex);
    // the worker submits, D3D11 copies into a flip-model DXGI swapchain and presents.
    bool _dxgi{false};
    struct Dxgi;
    Dxgi* _dx{nullptr};
    bool dxgiCreate();
    void dxgiRecreate();
    void dxgiDestroy();
    void runDxgiJob(const PresentJob& job, VkResult& sr, VkResult& pr, bool handOver, bool present = true);
    void dxgiHandOver(int slot, uint64_t frame);   // (a readback frame: the image to D3D11 after the readback)
    void dxgiPresent(int slot, uint64_t frame);
    // OpenDash DXGI present queue (AX_DXGI_QUEUE, default on): endFrame submits and queues only the present; the worker
    // presents in order (each waits in AcquireSync for its GPU work). endFrame blocks only while two are queued.
    struct DxPresent
    {
        int slot;
        uint64_t frame;
    };
    std::deque<DxPresent> _dxQueue;
    bool dxQueueOn() const;
    std::vector<OffscreenImage> _offImages;
    VkExtent2D _offExtent{};
    VkCommandPool _copyPool{VK_NULL_HANDLE};
    std::array<VkCommandBuffer, MAX_FRAMES_IN_FLIGHT> _copyCmds{};
    VkResult _acquireResult{VK_SUCCESS};
    bool _offPreAcquire{true}, _offPreValid{false};   // offscreen: the next slot's image acquired right after a present
    int _offPreSlot{0};
    uint32_t _offPreImage{0};
    VkResult _offPreResult{VK_SUCCESS};
    void runOffscreenJob(const PresentJob& job, VkResult& sr, VkResult& pr, VkResult& ar);
    void destroyOffscreenImages(std::vector<OffscreenImage>& imgs);
    VkResult _presentResult{VK_SUCCESS}, _submitResult{VK_SUCCESS};
    bool _preAcquire{false};  // the worker also acquires the next frame's image (AX_VK_WORKER_ACQUIRE=1; default: in beginFrame)
    bool _preValid{false};
    uint32_t _preImage{0};
    VkResult _preResult{VK_SUCCESS};
    bool _needAcquire{false};
    bool _passOpen{false};   // a render pass ended by the Renderer but kept open for the next same-target pass
    RenderTarget* _openRT{nullptr};
    void closeOpenPass();   // async: the image is acquired at the first screen pass (ensureAcquired)
    bool _frameSkipped{false};
    bool acquireImage();
    void ensureAcquired();
    void presentLoop();
    void drainPresent();  // waits until the worker is idle and handles its last result (main thread)

    // OpenDash: frame latency. Presents carry an id (VK_KHR_present_id / _id2) that a waiter thread follows to the screen;
    // waitFrameLatency holds the next frame until at most _maxQueued are not on screen; without it the acquire is the back pressure.
    int _presentWaitMode{0};   // 0 none, 1 v1, 2 v2 - for the current swapchain
    uint64_t _presentIdNext{0};   // the last id given to a frame (main thread)
    struct PresentWaitItem
    {
        VkSwapchainKHR swapchain;
        uint64_t id, frame;
    };
    std::deque<PresentWaitItem> _pwQueue;
    std::mutex _pwMutex, _pwSwapMutex;
    std::condition_variable _pwCv, _pwDoneCv;
    uint64_t _pwDisplayed{0};   // the newest id seen on screen (or given up on)
    bool _pwQuit{false};
    std::thread _pwThread;
    // (vsync off: no limit by default - a cap of 4 held a heavy level at 1163 fps, 1776 without.
    // AX_VK_MAX_QUEUED_FREE=4 = the old cap)
    int _maxQueuedVsync{1}, _maxQueuedFree{0};
    bool _earlyAcquire{false};   // (no present wait, vsync) acquire at waitFrameLatency
    void presentWaitLoop();
    void presentDone(VkResult pr, uint64_t id, uint64_t frame);   // after vkQueuePresentKHR (any thread)
    struct PresentIdChain
    {
        uint64_t id{0};
        VkPresentIdKHR v1{VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
        VkPresentId2KHR v2{VK_STRUCTURE_TYPE_PRESENT_ID_2_KHR};
    };
    void attachPresentId(VkPresentInfoKHR& pi, PresentIdChain& c, uint64_t id) const;

    void noteGpuDraw(std::size_t count);   // (OpenDash debug, AX_VK_GPUDRAWS)
    bool _gpuTiming{false};
    bool _gpuFrameQueries{false};   // OpenDash: per-frame GPU timestamps for g_axGpuFrameSec (vblank pacing, no present wait)
    VkQueryPool _gpuQueryPool{VK_NULL_HANDLE};
    float _gpuTimestampPeriod{1.f};
    std::array<bool, MAX_FRAMES_IN_FLIGHT> _gpuQueryValid{};

    RenderTargetImpl* _screenRT{nullptr};

    uint32_t _renderTargetWidth{0};
    uint32_t _renderTargetHeight{0};

    uint32_t _screenWidth{0};
    uint32_t _screenHeight{0};

    VkViewport _cachedViewport{.minDepth = 0.0f, .maxDepth = 1.0f};
    VkRect2D _cachedScissor{};

    ExtendedDynamicState _extendedDynamicState{};

    tlx::inlined_vector<VkDescriptorBufferInfo, 2> _descriptorBufferInfos;

    bool _swapchainDirty{false};
    bool _presentVsync{false};   // OpenDash: the vsync flag the swapchain was created with (a change recreates it)
    bool _presentFifo{false};    // OpenDash: the swapchain presents FIFO (vsync, or the only mode the surface has)
    bool _inFrame{false};
    bool _suboptimal{false};

    VkResult _lastError{VK_SUCCESS};
};
}  // namespace ax::rhi::vk
