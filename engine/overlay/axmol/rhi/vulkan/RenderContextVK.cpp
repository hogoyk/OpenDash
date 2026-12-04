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
#include "axmol/rhi/vulkan/RenderContextVK.h"
#include "axmol/rhi/vulkan/RenderTargetVK.h"
#include "axmol/rhi/vulkan/RenderPipelineVK.h"
#include "axmol/rhi/vulkan/DepthStencilStateVK.h"
#include "axmol/rhi/vulkan/VertexLayoutVK.h"
#include "axmol/rhi/vulkan/ProgramVK.h"
#include "axmol/rhi/vulkan/BufferVK.h"
#include "axmol/rhi/vulkan/TextureVK.h"
#include "axmol/rhi/vulkan/UtilsVK.h"
#include "axmol/rhi/vulkan/DriverVK.h"
#include "axmol/rhi/vulkan/SemaphorePoolVK.h"
#include "axmol/rhi/vulkan/OdVkHook.h"
#include "axmol/rhi/DriverContext.h"
#include "axmol/base/Logging.h"
#include "axmol/base/LatencyProbe.h"
#include "axmol/math/MathUtil.h"

#include <glad/vulkan.h>
#include <cassert>
#ifdef _WIN32
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    include <windows.h>
#    include <d3d11.h>
#    include <dxgi1_6.h>
#    pragma comment(lib, "d3d11.lib")
#    pragma comment(lib, "dxgi.lib")
#else
// (OpenDash: the present worker's spin-wait hint on non-Windows targets - Android Vulkan)
#    if defined(__aarch64__) || defined(__arm__)
#        define YieldProcessor() __asm__ __volatile__("yield")
#    elif defined(__x86_64__) || defined(__i386__)
#        define YieldProcessor() __builtin_ia32_pause()
#    else
#        define YieldProcessor() ((void)0)
#    endif
#endif
#include <cstdlib>
#include <chrono>
#include <algorithm>
// OpenDash debug: AX_VK_GPUDRAWS=1 times every draw (relative costs only: the timestamps serialise the pipeline) while
// g_axGpuDrawsOn is set; axGpuDrawsDump(path) writes the table.
#include <map>
#include <cstdio>
bool g_axGpuDrawsOn = false;
namespace odgpudraws
{
constexpr uint32_t K = 2048;
struct Key
{
    uint32_t type; uint64_t id; uint32_t bucket;
    bool operator<(const Key& o) const { return type != o.type ? type < o.type : id != o.id ? id < o.id : bucket < o.bucket; }
};
struct Slot { std::vector<Key> keys; bool valid = false, on = false; };
static bool enabled() { static const bool e = [] { const char* v = std::getenv("AX_VK_GPUDRAWS"); return v && v[0] == '1'; }(); return e; }
static VkQueryPool s_pool = VK_NULL_HANDLE;
static Slot s_slots[8];
static std::map<Key, std::pair<double, uint64_t>> s_agg;
static double s_frameMs = 0;
static uint64_t s_frames = 0;
static float s_period = 1.f;
}
void axGpuDrawsDump(const char* path)
{
    using namespace odgpudraws;
    FILE* f = std::fopen(path, "w");
    if (!f) return;
    std::fprintf(f, "frames %llu frame_ms %.4f\n", (unsigned long long)s_frames, s_frames ? s_frameMs / s_frames : 0.0);
    for (auto& [k, v] : s_agg)
        std::fprintf(f, "%u %llu %u %.5f %.3f\n", k.type, (unsigned long long)k.id, k.bucket, s_frames ? v.first / s_frames : 0.0,
                     s_frames ? (double)v.second / s_frames : 0.0);
    std::fclose(f);
}

namespace ax { extern std::atomic<uint64_t> g_axPresentThreadNative; }
namespace ax { extern bool g_axFrameLatencyFeedback; extern double g_axGpuFrameSec; bool presentVsyncWanted();
extern std::atomic<double> g_axPresentDoneSec; extern std::atomic<double> g_axDisplayedSec;
extern std::atomic<uint64_t> g_axDisplayedCount; }   // (Director.cpp)
extern std::size_t g_axUniformPeak;   // (OpenDash perf log, rhi/RenderContext.cpp)
extern unsigned long long g_axUniformOverflows;

namespace ax::rhi::vk
{
#ifdef _WIN32
// (the Win32 interop structs of VK_KHR_external_memory_win32 / VK_KHR_win32_keyed_mutex: glad declares them only under
// VK_USE_PLATFORM_WIN32_KHR, and it is included before this file can define it)
struct OdVkImportMemoryWin32HandleInfo
{
    VkStructureType sType;
    const void* pNext;
    VkExternalMemoryHandleTypeFlagBits handleType;
    HANDLE handle;
    LPCWSTR name;
};
struct OdVkWin32KeyedMutexAcquireReleaseInfo
{
    VkStructureType sType;
    const void* pNext;
    uint32_t acquireCount;
    const VkDeviceMemory* pAcquireSyncs;
    const uint64_t* pAcquireKeys;
    const uint32_t* pAcquireTimeouts;
    uint32_t releaseCount;
    const VkDeviceMemory* pReleaseSyncs;
    const uint64_t* pReleaseKeys;
};
static constexpr VkStructureType kOdImportMemoryWin32 = static_cast<VkStructureType>(1000073000);
static constexpr VkStructureType kOdKeyedMutexInfo    = static_cast<VkStructureType>(1000075000);
struct RenderContextImpl::Dxgi
{
    IDXGIFactory2* factory{};
    ID3D11Device* dev{};
    ID3D11DeviceContext* ctx{};
    IDXGISwapChain2* sc{};
    ID3D11Texture2D* bb{};
    HANDLE wait{};
    HWND hwnd{};
    bool tearing{false};
    UINT scFlags{0};
    UINT w{0}, h{0};
    int latency{-1};
    ID3D11Texture2D* tex[MAX_FRAMES_IN_FLIGHT]{};
    IDXGIKeyedMutex* km[MAX_FRAMES_IN_FLIGHT]{};
    HANDLE share[MAX_FRAMES_IN_FLIGHT]{};
    VkImage simg[MAX_FRAMES_IN_FLIGHT]{};          // (the shared textures imported into Vulkan)
    VkDeviceMemory smem[MAX_FRAMES_IN_FLIGHT]{};
    VkCommandPool pool{VK_NULL_HANDLE};
    VkCommandBuffer pre[MAX_FRAMES_IN_FLIGHT]{}, post[MAX_FRAMES_IN_FLIGHT]{};
    uint64_t presents{0}, skipped{0};
    bool direct{false};   // (AX_DXGI_DIRECT=1: the frame renders straight into the shared texture - no Vulkan-side copy)
    std::deque<std::pair<UINT, uint64_t>> shown;   // (latency probe: present count -> Director frame, until seen on screen)
};
#endif

// OpenDash: 5, not 3 - an uncapped IMMEDIATE swapchain with 3 images made every acquire wait for the GPU / display
// (B 1535 -> 2068 fps; 6 and 8 measured no better)
static constexpr uint32_t kPreferredSwapchainImageCount = 6;   // (5 -> 6 after the pass merge: B 3183 -> 3222)

/*
 * Helper: map PrimitiveType to VkPrimitiveTopology
 *
 * In the current Axmol Vulkan backend, LINE_LOOP is not supported in order
 * to reduce the number of PSOs (Pipeline State Objects). Vulkan does not
 * provide a native LINE_LOOP topology; it must be emulated using LINE_STRIP
 * with primitiveRestartEnable, which requires additional pipeline variants.
 *
 * If future contributors need LINE_LOOP support, they can:
 *   1. Extend this mapping to include LINE_LOOP → LINE_STRIP,
 *   2. Create additional pipelines with primitiveRestart enabled,
 *   3. Or contact the Axmol maintainers to discuss adding official support.
 *
 * By default, Axmol relies on TRIANGLE_LIST and other common topologies,
 * which cover the majority of rendering scenarios.
 */

static constexpr VkPrimitiveTopology kPrimitiveTopologyMap[] = {
    VK_PRIMITIVE_TOPOLOGY_POINT_LIST,     // POINT
    VK_PRIMITIVE_TOPOLOGY_LINE_LIST,      // LINE
    VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,     // LINE_LOOP (Not present in Vulkan, LINE_STRIP)
    VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,     // LINE_STRIP
    VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,  // TRIANGLE
    VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP  // TRIANGLE_STRIP
};

static VkPrimitiveTopology toVkPrimitiveTopology(PrimitiveType type)
{
    if (type == PrimitiveType::LINE_LOOP) [[unlikely]]
    {
        AXLOGE("axmol-vulkan RHI doesn't support LINE_LOOP");
    }
    return kPrimitiveTopologyMap[(size_t)type];
}

// Helper: map IndexFormat to VkIndexType
static VkIndexType toVkIndexType(IndexFormat fmt)
{
    switch (fmt)
    {
    case IndexFormat::U_SHORT:
        return VK_INDEX_TYPE_UINT16;
    case IndexFormat::U_INT:
        return VK_INDEX_TYPE_UINT32;
    default:
        return VK_INDEX_TYPE_UINT32;
    }
}

inline bool operator==(const VkViewport& a, const VkViewport& b)
{
    return MathUtil::fuzzyEquals(a.x, b.x) && MathUtil::fuzzyEquals(a.y, b.y) &&
           MathUtil::fuzzyEquals(a.width, b.width) && MathUtil::fuzzyEquals(a.height, b.height);
}

inline bool operator==(const VkRect2D& a, const VkRect2D& b)
{
    return a.offset.x == b.offset.x && a.offset.y == b.offset.y && a.extent.width == b.extent.width &&
           a.extent.height == b.extent.height;
}

static void destroySemphores(tlx::pod_vector<VkSemaphore>& semaphores, VkDevice device)
{
    for (auto semaphore : semaphores)
        vkDestroySemaphore(device, semaphore, nullptr);
    semaphores.clear();
}

// NOTE: This implementation assumes the existence of a Vulkan driver context that owns device, queues,
// swapchain, render pass, and descriptor management. Adapt integration points to your driver as needed.

RenderContextImpl* s_odvkImpl = nullptr;

::ax::odvk::Ctx RenderContextImpl::odvkCtx() const
{
    ::ax::odvk::Ctx c;
    c.dev            = _device;
    c.phys           = _driver->getPhysical();
    c.queueFamily    = _driver->getGraphicsQueueFamily();
    c.cmd            = _inFrame ? _currentCmdBuffer : VK_NULL_HANDLE;
    c.pass           = _currentRT ? static_cast<RenderTargetImpl*>(_currentRT)->getVkRenderPass() : VK_NULL_HANDLE;
    c.frameIndex     = _frameIndex;
    c.framesInFlight = MAX_FRAMES_IN_FLIGHT;
    c.fenceValue     = _frameFenceValue;
    c.width          = _renderTargetWidth;
    c.height         = _renderTargetHeight;
    return c;
}
void RenderContextImpl::odvkForget()
{
    _boundPipeline  = VK_NULL_HANDLE;
    _boundVB        = VK_NULL_HANDLE;
    _boundIB        = VK_NULL_HANDLE;
    _boundInstanced = false;
    _programState   = nullptr;
    _vertexLayout   = nullptr;
}

RenderContextImpl::RenderContextImpl(DriverImpl* driver, SurfaceHandle surface)
{
    s_odvkImpl = this;
    _driver        = driver;
    _surface       = static_cast<VkSurfaceKHR>(surface);
    _graphicsQueue = driver->getGraphicsQueue();
    _presentQueue  = driver->getPresentQueue();
    _device        = driver->getDevice();

    // Create a command pool for allocating command buffers
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = driver->getGraphicsQueueFamily();
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkResult vr               = vkCreateCommandPool(_device, &poolInfo, nullptr, &_commandPool);
    AXASSERT(vr == VK_SUCCESS, "vkCreateCommandPool failed");

    auto& extent  = driver->getSurfaceInitialExtent();
    _screenWidth  = extent.width;
    _screenHeight = extent.height;

    _screenRT = new RenderTargetImpl(_driver, true);

    // OpenDash present pipeline (decided before the first swapchain): a present worker (AX_VK_SYNC_PRESENT=1 = inline) and
    // optionally OFFSCREEN frames (AX_VK_OFFSCREEN=1): each slot renders into its own image the worker copies and presents.
    {
        const char* syncPresent = std::getenv("AX_VK_SYNC_PRESENT");
        _asyncPresent           = !(syncPresent && syncPresent[0] == '1');
        // (opt-in elsewhere, slower: the extra copy costs more GPU time than the overlap gains. Android: default ON
        // (AX_VK_OFFSCREEN=0 = off): a frame drawn into the swapchain image waits for the compositor to release it)
        const char* off         = std::getenv("AX_VK_OFFSCREEN");
#if defined(__ANDROID__)
        _offscreen              = _asyncPresent && !(off && off[0] == '0');
#else
        _offscreen              = _asyncPresent && off && off[0] == '1';
#endif
#ifdef _WIN32
        // (DXGI present: offscreen frames into D3D11 shared textures - see RenderContextImpl::Dxgi)
        _dxgi = _asyncPresent && driver->hasDxgiInterop() && driver->getNativeWindow() && dxgiCreate();
        if (_dxgi)
            _offscreen = true;
#endif
        const char* noOffPre    = std::getenv("AX_VK_NO_OFFSCREEN_PREACQUIRE");
        _offPreAcquire          = !(noOffPre && noOffPre[0] == '1');
        _screenRT->setOffscreenScreen(_offscreen);
        if (_offscreen && !_dxgi)
        {
            VkCommandPoolCreateInfo cpi{};
            cpi.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
            cpi.queueFamilyIndex = driver->getGraphicsQueueFamily();
            cpi.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            vr                   = vkCreateCommandPool(_device, &cpi, nullptr, &_copyPool);
            AXASSERT(vr == VK_SUCCESS, "vkCreateCommandPool failed");
            VkCommandBufferAllocateInfo ai{};
            ai.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            ai.commandPool        = _copyPool;
            ai.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ai.commandBufferCount = MAX_FRAMES_IN_FLIGHT;
            vr                    = vkAllocateCommandBuffers(_device, &ai, _copyCmds.data());
            AXASSERT(vr == VK_SUCCESS, "vkAllocateCommandBuffers failed");
        }
    }

    // frame latency: AX_VK_MAX_QUEUED=<n> (vsync, default 1) / AX_VK_MAX_QUEUED_FREE=<n> (vsync off, default 0) frames
    // presented but not on screen yet when a frame starts; 0 = no limit (vsync off: a small limit caps the frame rate).
    if (const char* e = std::getenv("AX_VK_MAX_QUEUED"))
        _maxQueuedVsync = std::max(0, std::atoi(e));
    if (const char* e = std::getenv("AX_VK_MAX_QUEUED_FREE"))
        _maxQueuedFree = std::max(0, std::atoi(e));
    createCommandBuffers();
    recreateSwapchain();

    // create frame fence objects
    constexpr VkFenceCreateInfo fenceInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                                          .flags = VK_FENCE_CREATE_SIGNALED_BIT};

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
    {
        if (vkCreateFence(_device, &fenceInfo, nullptr, &_inFlightFences[i]) != VK_SUCCESS)
        {
            AXASSERT(false, "failed to create synchronization objects for a frame!");
        }
    }

    // reserve descriptor sets
    _descriptorWritesPerFrame.reserve(16);
    _descriptorImageInfosPerFrame.reserve(16);

    // Create per-frame uniform ring buffers (capacity can be tuned)
    createUniformRingBuffers(16 * 1024 * 1024);  // 16 MB per frame (OpenDash: GPU-pose runs carry their owner tables)

    // OpenDash: AX_VK_GPUTIME=1 measures every frame's GPU time and the CPU's fence wait. Without present wait GPU time is
    // measured anyway (g_axGpuFrameSec): Windows' vblank pacing needs to know when the GPU cannot finish within a refresh.
    const char* gt = std::getenv("AX_VK_GPUTIME");
    const bool gpuTime = gt && gt[0] == '1';
#ifdef _WIN32
    const bool frameQueries = _driver->presentWaitVersion() == 0;
#else
    const bool frameQueries = false;   // (only the Windows loop paces by vblank)
#endif
    if (gpuTime || frameQueries)
    {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(_driver->getPhysical(), &props);
        _gpuTimestampPeriod = props.limits.timestampPeriod;
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType  = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = MAX_FRAMES_IN_FLIGHT * 2;
        const bool ok    = vkCreateQueryPool(_device, &qi, nullptr, &_gpuQueryPool) == VK_SUCCESS;
        _gpuTiming       = ok && gpuTime;
        _gpuFrameQueries = ok;
    }
    if (odgpudraws::enabled())
    {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(_driver->getPhysical(), &props);
        odgpudraws::s_period = props.limits.timestampPeriod;
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType  = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = MAX_FRAMES_IN_FLIGHT * odgpudraws::K;
        vkCreateQueryPool(_device, &qi, nullptr, &odgpudraws::s_pool);
    }

    // The worker also acquires the next image when it has a core of its own (AX_VK_WORKER_MASK, or always on Linux desktop:
    // Mesa's Wayland acquire is costly); unpinned it slows the main thread. AX_VK_WORKER_ACQUIRE / _SPIN = 0 / 1 force it.
    const char* workerAcq   = std::getenv("AX_VK_WORKER_ACQUIRE");
    const char* workerSpin  = std::getenv("AX_VK_WORKER_SPIN");
    const bool pinned       = std::getenv("AX_VK_WORKER_MASK") != nullptr;
#if defined(__linux__) && !defined(__ANDROID__)
    const bool linuxDesktop = true;
#else
    const bool linuxDesktop = false;
#endif
    _preAcquire             = _asyncPresent && (workerAcq ? workerAcq[0] == '1' : pinned || linuxDesktop);
    _presentSpin            = workerSpin ? workerSpin[0] == '1' : pinned;
    if (_asyncPresent)
        _presentThread = std::thread([this] { presentLoop(); });
    if (_driver->presentWaitVersion() > 0)
        _pwThread = std::thread([this] { presentWaitLoop(); });
}

void RenderContextImpl::attachPresentId(VkPresentInfoKHR& pi, PresentIdChain& c, uint64_t id) const
{
    if (!id)
        return;
    c.id = id;
    if (_presentWaitMode == 1)
    {
        c.v1.swapchainCount = 1;
        c.v1.pPresentIds    = &c.id;
        pi.pNext            = &c.v1;
    }
    else if (_presentWaitMode == 2)
    {
        c.v2.swapchainCount = 1;
        c.v2.pPresentIds    = &c.id;
        pi.pNext            = &c.v2;
    }
}

void RenderContextImpl::presentDone(VkResult pr, uint64_t id, uint64_t frame)
{
    // (Draw Divide: when the drawn frame's present returned - the platform loop times its frames to the vblank by it)
    ax::g_axPresentDoneSec.store(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(),
                                 std::memory_order_relaxed);
    latprobe::record('P', frame, latprobe::on() ? latprobe::now() : 0.0, (double)id);
    if (!id)
        return;
    {
        std::lock_guard<std::mutex> lk(_pwMutex);
        if (pr == VK_SUCCESS || pr == VK_SUBOPTIMAL_KHR)
            _pwQueue.push_back({_swapchain, id, frame});
        else if (_pwDisplayed < id)
            _pwDisplayed = id;   // (never shown: nothing to wait for)
    }
    _pwCv.notify_all();
    _pwDoneCv.notify_all();
}

// the present-wait thread: follows every present id to the screen, in order
void RenderContextImpl::presentWaitLoop()
{
    std::unique_lock<std::mutex> lk(_pwMutex);
    for (;;)
    {
        _pwCv.wait(lk, [this] { return _pwQuit || !_pwQueue.empty(); });
        if (_pwQuit)
            return;
        const PresentWaitItem item = _pwQueue.front();
        lk.unlock();
        VkResult r = VK_ERROR_OUT_OF_DATE_KHR;
        {
            std::lock_guard<std::mutex> sl(_pwSwapMutex);   // (the swapchain stays alive meanwhile)
            if (item.swapchain == _swapchain)
            {
                constexpr uint64_t timeout = 50000000;   // 50 ms, then look again (quit / a new swapchain)
                if (_presentWaitMode == 1)
                    r = vkWaitForPresentKHR(_device, item.swapchain, item.id, timeout);
                else if (_presentWaitMode == 2)
                {
                    VkPresentWait2InfoKHR wi{VK_STRUCTURE_TYPE_PRESENT_WAIT_2_INFO_KHR};
                    wi.presentId = item.id;
                    wi.timeout   = timeout;
                    r            = vkWaitForPresent2KHR(_device, item.swapchain, &wi);
                }
            }
        }
        const double t = latprobe::on() ? latprobe::now() : 0.0;
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)
        {
            // (the Linux loop's vblank clock: when this frame was seen on screen)
            ax::g_axDisplayedSec.store(
                std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(),
                std::memory_order_relaxed);
            ax::g_axDisplayedCount.fetch_add(1, std::memory_order_release);
        }
        lk.lock();
        // still not on screen after the timeout (a minimized window never shows it): wait on while it is the newest
        // present, give up on it once a newer one exists (a frame in waitFrameLatency is bounded by its own timeout)
        if (r == VK_TIMEOUT && !_pwQuit && _pwQueue.size() == 1 && _pwQueue.front().id == item.id)
            continue;
        if (!_pwQueue.empty() && _pwQueue.front().id == item.id)
            _pwQueue.pop_front();
        if (_pwDisplayed < item.id)
            _pwDisplayed = item.id;
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)
            latprobe::record('D', item.frame, t, (double)item.id);
        _pwDoneCv.notify_all();
    }
}

void RenderContextImpl::waitFrameLatency()
{
#ifdef _WIN32
    if (_dxgi)
    {
        // (the swapchain's frame-latency waitable: signalled while fewer than its maximum frames are queued)
        if (_dx && _dx->wait && ax::g_axFrameLatencyFeedback)
            WaitForSingleObjectEx(_dx->wait, 100, TRUE);
        return;
    }
#endif
    if (_presentWaitMode)
    {
        const int maxQueued = _presentFifo ? _maxQueuedVsync : _maxQueuedFree;
        if (maxQueued <= 0 || _presentIdNext <= (uint64_t)maxQueued)
            return;
        const uint64_t target = _presentIdNext - (uint64_t)maxQueued;   // every id up to this one on screen
        std::unique_lock<std::mutex> lk(_pwMutex);
        // (bounded: a frame the display never shows - minimized, occluded - must not freeze the game)
        _pwDoneCv.wait_for(lk, std::chrono::milliseconds(100), [&] { return _pwDisplayed >= target || _pwQuit; });
        return;
    }
    // no present wait: under vsync the acquire is the display's back pressure - take it here, before the input
    if (!_earlyAcquire || !_asyncPresent || _offscreen || _preValid || _swapchainDirty || _lastError)
        return;
    drainPresent();
    if (_preValid || _swapchainDirty || _lastError)
        return;
    vkWaitForFences(_device, 1, &_inFlightFences[_frameIndex], VK_TRUE, UINT64_MAX);
    uint32_t img = 0;
    const VkResult ar = vkAcquireNextImageKHR(_device, _swapchain, UINT64_MAX, _presentCompleteSemaphores[_frameIndex],
                                              VK_NULL_HANDLE, &img);
    _preValid  = true;
    _preResult = ar;
    _preImage  = img;
}

bool RenderContextImpl::pollFrameLatency()
{
#ifdef _WIN32
    if (_dxgi)
    {
        // (a zero wait on the frame-latency waitable: signalled = it is taken, as waitFrameLatency's wait would)
        if (_dx && _dx->wait && ax::g_axFrameLatencyFeedback)
            return WaitForSingleObjectEx(_dx->wait, 0, TRUE) == WAIT_OBJECT_0;
        return true;
    }
#endif
    if (_presentWaitMode)
    {
        const int maxQueued = _presentFifo ? _maxQueuedVsync : _maxQueuedFree;
        if (maxQueued <= 0 || _presentIdNext <= (uint64_t)maxQueued)
            return true;
        const uint64_t target = _presentIdNext - (uint64_t)maxQueued;
        std::lock_guard<std::mutex> lk(_pwMutex);
        return _pwDisplayed >= target || _pwQuit;
    }
    return true;   // (no feedback: the display's back pressure is the acquire)
}

void RenderContextImpl::destroyOffscreenImages(std::vector<OffscreenImage>& imgs)
{
    for (auto& oi : imgs)
    {
        if (oi.mem != VK_NULL_HANDLE)
        {
            vkDestroyImage(_device, oi.image, nullptr);
            vkFreeMemory(_device, oi.mem, nullptr);
        }
        else if (oi.image != VK_NULL_HANDLE)
            vmaDestroyImage(_driver->getVmaAllocator(), oi.image, oi.alloc);
    }
    imgs.clear();
}

#ifdef _WIN32
// ---- OpenDash: DXGI present: D3D11 on the Vulkan adapter (same LUID), per slot a shared texture + keyed mutex ----
// Key 0 = Vulkan (submit acquires 0, releases 1), key 1 = D3D11 (acquires 1, copies to the back buffer, releases 0).

template <class T>
static void dxRelease(T*& p)
{
    if (p)
        p->Release();
    p = nullptr;
}

bool RenderContextImpl::dxgiCreate()
{
    auto physical = _driver->getPhysical();
    VkPhysicalDeviceIDProperties idp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p2.pNext = &idp;
    vkGetPhysicalDeviceProperties2(physical, &p2);
    if (!idp.deviceLUIDValid)
        return false;
    // (the frame image format must be importable from a D3D11 texture)
    {
        VkPhysicalDeviceExternalImageFormatInfo ext{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
        ext.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
        VkPhysicalDeviceImageFormatInfo2 fi{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
        fi.pNext  = &ext;
        fi.format = VK_FORMAT_B8G8R8A8_UNORM;
        fi.type   = VK_IMAGE_TYPE_2D;
        fi.tiling = VK_IMAGE_TILING_OPTIMAL;
        fi.usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VkExternalImageFormatProperties ep{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
        VkImageFormatProperties2 fp{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
        fp.pNext = &ep;
        if (vkGetPhysicalDeviceImageFormatProperties2(physical, &fi, &fp) != VK_SUCCESS ||
            !(ep.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))
        {
            AXLOGW("axmol: DXGI present: D3D11 textures not importable");
            return false;
        }
    }
    auto d  = std::make_unique<Dxgi>();
    d->hwnd = static_cast<HWND>(_driver->getNativeWindow());
    LUID luid;
    std::memcpy(&luid, idp.deviceLUID, sizeof(luid));
    IDXGIFactory4* f4 = nullptr;
    IDXGIAdapter1* adapter = nullptr;
    bool ok = SUCCEEDED(CreateDXGIFactory2(0, IID_PPV_ARGS(&d->factory))) &&
              SUCCEEDED(d->factory->QueryInterface(IID_PPV_ARGS(&f4))) && SUCCEEDED(f4->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)));
    if (ok)
    {
        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        ok = SUCCEEDED(D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &d->dev,
                                         nullptr, &d->ctx));
    }
    if (ok)
    {
        IDXGIFactory5* f5 = nullptr;
        BOOL tear         = FALSE;
        if (SUCCEEDED(d->factory->QueryInterface(IID_PPV_ARGS(&f5))) &&
            SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tear, sizeof(tear))))
            d->tearing = tear != FALSE;
        dxRelease(f5);
        RECT rc{};
        GetClientRect(d->hwnd, &rc);
        d->w = std::max<UINT>(1, rc.right - rc.left);
        d->h = std::max<UINT>(1, rc.bottom - rc.top);
        d->scFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (d->tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width            = d->w;
        sd.Height           = d->h;
        sd.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount      = 3;
        sd.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.AlphaMode        = DXGI_ALPHA_MODE_IGNORE;
        sd.Flags            = d->scFlags;
        IDXGISwapChain1* sc1 = nullptr;
        ok = SUCCEEDED(d->factory->CreateSwapChainForHwnd(d->dev, d->hwnd, &sd, nullptr, nullptr, &sc1)) &&
             SUCCEEDED(sc1->QueryInterface(IID_PPV_ARGS(&d->sc)));
        dxRelease(sc1);
        if (ok)
        {
            d->factory->MakeWindowAssociation(d->hwnd, DXGI_MWA_NO_ALT_ENTER);
            d->wait = d->sc->GetFrameLatencyWaitableObject();
        }
    }
    dxRelease(adapter);
    dxRelease(f4);
    if (ok)
    {
        VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cpi.queueFamilyIndex = _driver->getGraphicsQueueFamily();
        cpi.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        ok = vkCreateCommandPool(_device, &cpi, nullptr, &d->pool) == VK_SUCCESS;
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool        = d->pool;
        ai.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = MAX_FRAMES_IN_FLIGHT;
        ok = ok && vkAllocateCommandBuffers(_device, &ai, d->pre) == VK_SUCCESS &&
             vkAllocateCommandBuffers(_device, &ai, d->post) == VK_SUCCESS;
    }
    _dx = d.release();
    if (!ok)
    {
        AXLOGW("axmol: DXGI present unavailable, Vulkan swapchain");
        dxgiDestroy();
        return false;
    }
    AXLOGI("axmol: DXGI present (flip model, tearing {})", _dx->tearing);
    return true;
}

void RenderContextImpl::dxgiDestroy()
{
    if (!_dx)
        return;
    Dxgi& d = *_dx;
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
    {
        if (d.simg[i] != VK_NULL_HANDLE && !d.direct)
            vkDestroyImage(_device, d.simg[i], nullptr);
        if (d.smem[i] != VK_NULL_HANDLE && !d.direct)
            vkFreeMemory(_device, d.smem[i], nullptr);
        d.simg[i] = VK_NULL_HANDLE;
        d.smem[i] = VK_NULL_HANDLE;
        dxRelease(d.km[i]);
        dxRelease(d.tex[i]);
        if (d.share[i])
            CloseHandle(d.share[i]);
        d.share[i] = nullptr;
    }
    dxRelease(d.bb);
    if (d.wait)
        CloseHandle(d.wait);
    dxRelease(d.sc);
    if (d.ctx)
        d.ctx->Flush();
    dxRelease(d.ctx);
    dxRelease(d.dev);
    dxRelease(d.factory);
    if (d.pool != VK_NULL_HANDLE)
        vkDestroyCommandPool(_device, d.pool, nullptr);
    delete _dx;
    _dx = nullptr;
}

// (the device is idle: start-up, or beginFrame's vkDeviceWaitIdle) - the swapchain buffers and the shared frame images
// at the window's client size, the screen target rebuilt on them
void RenderContextImpl::dxgiRecreate()
{
    Dxgi& d = *_dx;
    // (OpenDash Draw Divide presents its once-per-refresh frames FIFO too: ax::presentVsyncWanted)
    _presentVsync      = ax::presentVsyncWanted();
    _presentFifo       = _presentVsync;
    _presentWaitMode   = 0;
    _earlyAcquire      = false;
    RECT rc{};
    GetClientRect(d.hwnd, &rc);
    const UINT w = (UINT)std::max<LONG>(0, rc.right - rc.left), h = (UINT)std::max<LONG>(0, rc.bottom - rc.top);
    const bool sizeChanged = w > 0 && h > 0 && (w != d.w || h != d.h);
    if (sizeChanged || _offImages.empty())
    {
        if (!_offImages.empty())
        {
            _screenRT->cleanupResources();
            _driver->destroyStaleResources();
        }
        auto old = std::move(_offImages);
        _offImages.clear();
        destroyOffscreenImages(old);
        dxRelease(d.bb);
        for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
        {
            if (d.simg[i] != VK_NULL_HANDLE && !d.direct)
                vkDestroyImage(_device, d.simg[i], nullptr);
            if (d.smem[i] != VK_NULL_HANDLE && !d.direct)
                vkFreeMemory(_device, d.smem[i], nullptr);
            d.simg[i] = VK_NULL_HANDLE;
            d.smem[i] = VK_NULL_HANDLE;
            dxRelease(d.km[i]);
            dxRelease(d.tex[i]);
            if (d.share[i])
                CloseHandle(d.share[i]);
            d.share[i] = nullptr;
        }
        d.ctx->ClearState();
        d.ctx->Flush();
        if (sizeChanged)
        {
            d.w = w;
            d.h = h;
            if (FAILED(d.sc->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, d.scFlags)))
                AXLOGE("axmol: DXGI ResizeBuffers failed");
        }
        d.sc->GetBuffer(0, IID_PPV_ARGS(&d.bb));
        _offExtent = {d.w, d.h};
        // (AMD renders straight into the shared texture, saving a full-screen copy; Intel loses GPU time that way, with
        // no render compression on shared textures. AX_DXGI_DIRECT=1 / 0 forces it.)
        d.direct = [this] { const char* e = std::getenv("AX_DXGI_DIRECT"); return e ? *e == '1' : _driver->hasDxgiDirect(); }();
        tlx::pod_vector<VkImage> imgs;
        for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
        {
            D3D11_TEXTURE2D_DESC td{};
            td.Width            = d.w;
            td.Height           = d.h;
            td.MipLevels        = 1;
            td.ArraySize        = 1;
            td.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags        = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            td.MiscFlags        = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            IDXGIResource1* res = nullptr;
            bool ok = SUCCEEDED(d.dev->CreateTexture2D(&td, nullptr, &d.tex[i])) &&
                      SUCCEEDED(d.tex[i]->QueryInterface(IID_PPV_ARGS(&d.km[i]))) &&
                      SUCCEEDED(d.tex[i]->QueryInterface(IID_PPV_ARGS(&res))) &&
                      SUCCEEDED(res->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr,
                                                        &d.share[i]));
            dxRelease(res);
            VK_REQUIRE_EXPR(ok, "DXGI present: shared texture failed");

            VkExternalMemoryImageCreateInfo emi{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
            emi.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
            VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ici.pNext         = &emi;
            ici.imageType     = VK_IMAGE_TYPE_2D;
            ici.format        = VK_FORMAT_B8G8R8A8_UNORM;
            ici.extent        = {d.w, d.h, 1};
            ici.mipLevels     = 1;
            ici.arrayLayers   = 1;
            ici.samples       = VK_SAMPLE_COUNT_1_BIT;
            ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
            ici.usage         = d.direct ? (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT) : VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
            ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            VkResult r = vkCreateImage(_device, &ici, nullptr, &d.simg[i]);
            VK_REQUIRE(r, "DXGI present: vkCreateImage failed");
            VkMemoryRequirements req{};
            vkGetImageMemoryRequirements(_device, d.simg[i], &req);
            VkPhysicalDeviceMemoryProperties mp{};
            vkGetPhysicalDeviceMemoryProperties(_driver->getPhysical(), &mp);
            uint32_t type = UINT32_MAX;
            for (uint32_t t = 0; t < mp.memoryTypeCount && type == UINT32_MAX; t++)
                if ((req.memoryTypeBits & (1u << t)) && (mp.memoryTypes[t].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
                    type = t;
            for (uint32_t t = 0; t < mp.memoryTypeCount && type == UINT32_MAX; t++)
                if (req.memoryTypeBits & (1u << t))
                    type = t;
            OdVkImportMemoryWin32HandleInfo imp{kOdImportMemoryWin32};
            imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
            imp.handle     = d.share[i];
            VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
            ded.image = d.simg[i];
            imp.pNext = &ded;
            VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            mai.pNext           = &imp;
            mai.allocationSize  = req.size;
            mai.memoryTypeIndex = type;
            r = vkAllocateMemory(_device, &mai, nullptr, &d.smem[i]);
            VK_REQUIRE(r, "DXGI present: importing the shared texture failed");
            r = vkBindImageMemory(_device, d.simg[i], d.smem[i], 0);
            VK_REQUIRE(r, "DXGI present: vkBindImageMemory failed");

            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            if (d.direct)
            {
                // the frame image IS the shared texture (owned by _offImages from here: the imported memory); pre: in from
                // D3D11 (contents discarded) to the screen pass's layout, post: back out to D3D11
                OffscreenImage oi{};
                oi.image = d.simg[i];
                oi.mem   = d.smem[i];
                _offImages.push_back(oi);
                imgs.push_back(oi.image);
                VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
                b.image               = d.simg[i];
                b.subresourceRange    = range;
                b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
                b.dstQueueFamilyIndex = _driver->getGraphicsQueueFamily();
                b.srcAccessMask       = 0;
                b.dstAccessMask       = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
                b.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
                b.newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                vkResetCommandBuffer(d.pre[i], 0);
                vkBeginCommandBuffer(d.pre[i], &bi);
                vkCmdPipelineBarrier(d.pre[i], VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                                     nullptr, 0, nullptr, 1, &b);
                vkEndCommandBuffer(d.pre[i]);
                b.srcQueueFamilyIndex = _driver->getGraphicsQueueFamily();
                b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
                b.srcAccessMask       = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;   // (the screen pass left it TRANSFER_SRC)
                b.dstAccessMask       = 0;
                b.oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                b.newLayout           = VK_IMAGE_LAYOUT_GENERAL;
                vkResetCommandBuffer(d.post[i], 0);
                vkBeginCommandBuffer(d.post[i], &bi);
                vkCmdPipelineBarrier(d.post[i], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
                vkEndCommandBuffer(d.post[i]);
                continue;
            }
            // the frame image (rendered into; an ordinary device image)
            VkImageCreateInfo fci = ici;
            fci.pNext = nullptr;
            fci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            VmaAllocationCreateInfo aci{};
            aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            OffscreenImage oi{};
            r = vmaCreateImage(_driver->getVmaAllocator(), &fci, &aci, &oi.image, &oi.alloc, nullptr);
            VK_REQUIRE(r, "DXGI present: vmaCreateImage (frame) failed");
            _offImages.push_back(oi);
            imgs.push_back(oi.image);

            // pre: into the frame (contents discarded); post: out to D3D11
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image               = oi.image;
            b.subresourceRange    = range;
            vkResetCommandBuffer(d.pre[i], 0);
            vkBeginCommandBuffer(d.pre[i], &bi);
            b.srcAccessMask = 0;
            b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
            b.oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            vkCmdPipelineBarrier(d.pre[i], VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                                 nullptr, 0, nullptr, 1, &b);
            vkEndCommandBuffer(d.pre[i]);
            vkResetCommandBuffer(d.post[i], 0);
            vkBeginCommandBuffer(d.post[i], &bi);
            VkImageMemoryBarrier pb[2]{b, b};
            pb[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;   // (the render pass left it TRANSFER_SRC)
            pb[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            pb[0].oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            pb[0].newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            pb[1].image         = d.simg[i];
            pb[1].srcAccessMask = 0;
            pb[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            pb[1].oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED;
            pb[1].newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            vkCmdPipelineBarrier(d.post[i], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, pb);
            VkImageCopy region{};
            region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.extent         = {d.w, d.h, 1};
            vkCmdCopyImage(d.post[i], oi.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, d.simg[i],
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            pb[1].srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT;
            pb[1].dstAccessMask       = 0;
            pb[1].oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            pb[1].newLayout           = VK_IMAGE_LAYOUT_GENERAL;
            pb[1].srcQueueFamilyIndex = _driver->getGraphicsQueueFamily();
            pb[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
            vkCmdPipelineBarrier(d.post[i], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0,
                                 nullptr, 1, &pb[1]);
            vkEndCommandBuffer(d.post[i]);
        }
        _screenRT->rebuildSwapchainAttachments(imgs, _offExtent, PixelFormat::BGRA8, VK_FORMAT_B8G8R8A8_UNORM);
    }
    // frame latency: the swapchain's waitable object (waitFrameLatency) - at most this many frames queued
    const int lat = _presentVsync ? _maxQueuedVsync : _maxQueuedFree;
    if (lat != d.latency)
    {
        d.latency = lat;
        d.sc->SetMaximumFrameLatency((UINT)std::clamp(lat > 0 ? lat : 3, 1, 16));
    }
    ax::g_axFrameLatencyFeedback = d.wait != nullptr && lat > 0;
    _screenWidth    = d.w;
    _screenHeight   = d.h;
    _frameIndex     = 0;
    _imageIndex     = 0;
    _lastError      = VK_SUCCESS;
    _suboptimal     = false;
    _swapchainDirty = false;
}

// submit {pre, the frame, post} under the keyed mutex: key 0 in, key 1 out (handOver; a readback frame leaves out post and
// the mutex - dxgiHandOver after the readback), then the present
void RenderContextImpl::runDxgiJob(const PresentJob& job, VkResult& sr, VkResult& pr, bool handOver, bool present)
{
    Dxgi& d            = *_dx;
    const int s        = job.slot;
    const auto t0      = std::chrono::steady_clock::now();
    VkCommandBuffer cb[3] = {d.pre[s], job.cmd, d.post[s]};
    const uint64_t k0 = 0, k1 = 1;
    const uint32_t tmo = INFINITE;
    VkDeviceMemory mem = d.smem[s];
    OdVkWin32KeyedMutexAcquireReleaseInfo km{kOdKeyedMutexInfo};
    km.acquireCount     = 1;
    km.pAcquireSyncs    = &mem;
    km.pAcquireKeys     = &k0;
    km.pAcquireTimeouts = &tmo;
    km.releaseCount     = 1;
    km.pReleaseSyncs    = &mem;
    km.pReleaseKeys     = &k1;
    OdVkWin32KeyedMutexAcquireReleaseInfo km0 = km;   // (direct: a readback frame renders into the shared texture too)
    km0.pReleaseKeys = &k0;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.pNext              = handOver ? &km : (d.direct ? &km0 : nullptr);   // (a readback frame: the shared texture is not touched yet)
    si.commandBufferCount = handOver ? 3 : 2;
    si.pCommandBuffers    = cb;
    {
        std::lock_guard<std::mutex> qlk(queueMutex());
        sr = vkQueueSubmit(_graphicsQueue, 1, &si, job.fence);
    }
    const auto t1 = std::chrono::steady_clock::now();
    pr = VK_SUCCESS;
    if (handOver && present && sr == VK_SUCCESS)
        dxgiPresent(s, job.frame);
    if (_gpuTiming)
    {
        g_axSubmitMsSum += std::chrono::duration<double, std::milli>(t1 - t0).count();
        g_axPresentMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    }
}

void RenderContextImpl::dxgiHandOver(int slot, uint64_t frame)
{
    Dxgi& d            = *_dx;
    const uint64_t k0 = 0, k1 = 1;
    const uint32_t tmo = INFINITE;
    VkDeviceMemory mem = d.smem[slot];
    OdVkWin32KeyedMutexAcquireReleaseInfo km{kOdKeyedMutexInfo};
    km.acquireCount     = 1;
    km.pAcquireSyncs    = &mem;
    km.pAcquireKeys     = &k0;
    km.pAcquireTimeouts = &tmo;
    km.releaseCount     = 1;
    km.pReleaseSyncs    = &mem;
    km.pReleaseKeys     = &k1;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.pNext              = &km;
    si.commandBufferCount = 1;
    si.pCommandBuffers    = &d.post[slot];
    VkResult sr;
    {
        std::lock_guard<std::mutex> qlk(queueMutex());
        sr = vkQueueSubmit(_graphicsQueue, 1, &si, VK_NULL_HANDLE);
    }
    if (sr == VK_SUCCESS)
        dxgiPresent(slot, frame);
}

// (present worker) D3D11: the slot's frame into the back buffer, present - tearing when vsync is off
void RenderContextImpl::dxgiPresent(int slot, uint64_t frame)
{
    Dxgi& d = *_dx;
    // AX_DXGI_LOG=<file> (stutter probe): per present the QPC time (ms), the keyed-mutex wait for the frame's GPU work,
    // the copy + Present call (us) and the swapchain's present / sync refresh counts
    static FILE* plog = [] { const char* p = std::getenv("AX_DXGI_LOG"); return p ? std::fopen(p, "w") : nullptr; }();
    const auto p0 = std::chrono::steady_clock::now();
    const HRESULT a = d.km[slot]->AcquireSync(1, 1000);
    if (a != S_OK)
    {
        d.skipped++;
        return;   // (never released to D3D11 in time: the frame is dropped, the key stays as it is)
    }
    const auto p1 = std::chrono::steady_clock::now();
    d.ctx->CopyResource(d.bb, d.tex[slot]);
    d.km[slot]->ReleaseSync(0);
    const UINT flags = (!_presentVsync && d.tearing) ? DXGI_PRESENT_ALLOW_TEARING : 0;
    const HRESULT hr = d.sc->Present(_presentVsync ? 1 : 0, flags);
    if (plog)
    {
        const auto p2 = std::chrono::steady_clock::now();
        DXGI_FRAME_STATISTICS st{};
        d.sc->GetFrameStatistics(&st);
        std::fprintf(plog, "%.3f acq %.0f present %.0f pc %u prc %u src %u\n",
                     std::chrono::duration<double, std::milli>(p0.time_since_epoch()).count(),
                     std::chrono::duration<double, std::micro>(p1 - p0).count(), std::chrono::duration<double, std::micro>(p2 - p1).count(),
                     st.PresentCount, st.PresentRefreshCount, st.SyncRefreshCount);
        static unsigned n = 0;
        if (++n % 240 == 0)
            std::fflush(plog);
    }
    d.presents++;
    if (FAILED(hr))
        AXLOGE("axmol: DXGI Present failed {:#x}", (unsigned)hr);
    presentDone(VK_SUCCESS, 0, frame);
    // (OPENDASH_LATLOG: on-screen times from the swapchain's frame statistics - the latest present shown and its QPC time;
    // MSVC's steady_clock is QPC, the probe's clock)
    if (latprobe::on())
    {
        UINT pc = 0;
        if (SUCCEEDED(d.sc->GetLastPresentCount(&pc)))
            d.shown.emplace_back(pc, frame);
        DXGI_FRAME_STATISTICS st{};
        if (SUCCEEDED(d.sc->GetFrameStatistics(&st)) && st.SyncQPCTime.QuadPart)
        {
            static const double freq = [] {
                LARGE_INTEGER f;
                QueryPerformanceFrequency(&f);
                return (double)f.QuadPart;
            }();
            while (!d.shown.empty() && d.shown.front().first <= st.PresentCount)
            {
                if (d.shown.front().first == st.PresentCount)
                    latprobe::record('D', d.shown.front().second, (double)st.SyncQPCTime.QuadPart / freq, (double)st.PresentCount);
                d.shown.pop_front();
            }
        }
        while (d.shown.size() > 64)
            d.shown.pop_front();
    }
}
#endif

// Offscreen present (worker, or inline for a readback frame): acquire, copy the slot's frame image into the swapchain image,
// submit with the slot's fence, present. Without an image the frame's commands are still submitted so the fence signals.
void RenderContextImpl::runOffscreenJob(const PresentJob& job, VkResult& sr, VkResult& pr, VkResult& ar)
{
    const auto t0 = std::chrono::steady_clock::now();
    uint32_t img  = 0;
    if (_offPreValid && _offPreSlot == job.slot)
    {
        // (acquired right after the previous present: its semaphore has usually signalled by now - the copy batch
        // below then waits for nothing and the queue does not stall behind the presentation engine)
        _offPreValid = false;
        img          = _offPreImage;
        ar           = _offPreResult;
    }
    else
    {
        _offPreValid = false;
        ar           = vkAcquireNextImageKHR(_device, _swapchain, UINT64_MAX, job.waitSem, VK_NULL_HANDLE, &img);
    }
    const bool haveImage = ar == VK_SUCCESS || ar == VK_SUBOPTIMAL_KHR;
    if (ar == VK_SUBOPTIMAL_KHR)
        ar = VK_SUCCESS;
    const auto t1 = std::chrono::steady_clock::now();

    VkSubmitInfo si[2]{};
    si[0].sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si[0].commandBufferCount = 1;
    si[0].pCommandBuffers    = &job.cmd;
    uint32_t n               = 1;
    const VkPipelineStageFlags waitStage{VK_PIPELINE_STAGE_TRANSFER_BIT};
    VkSemaphore signal = VK_NULL_HANDLE;
    VkCommandBuffer cc = _copyCmds[job.slot];
    if (haveImage)
    {
        signal = _renderFinishedSemaphores[img];
        vkResetCommandBuffer(cc, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cc, &bi);
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier b[2]{};
        // the frame image: the render pass left it TRANSFER_SRC; make its colour writes visible to the copy
        b[0].sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b[0].srcAccessMask       = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        b[0].dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT;
        b[0].oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[0].newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b[0].image               = _offImages[job.slot].image;
        b[0].subresourceRange    = range;
        // the swapchain image: whatever it held -> TRANSFER_DST (after the acquire, waited at the transfer stage)
        b[1]               = b[0];
        b[1].srcAccessMask = 0;
        b[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b[1].oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED;
        b[1].newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[1].image         = _swapchainImages[img];
        vkCmdPipelineBarrier(cc, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, b);
        VkImageCopy region{};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.extent         = {_offExtent.width, _offExtent.height, 1};
        vkCmdCopyImage(cc, _offImages[job.slot].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, _swapchainImages[img],
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        VkImageMemoryBarrier pb = b[1];
        pb.srcAccessMask        = VK_ACCESS_TRANSFER_WRITE_BIT;
        pb.dstAccessMask        = 0;
        pb.oldLayout            = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        pb.newLayout            = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier(cc, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0,
                             nullptr, 1, &pb);
        vkEndCommandBuffer(cc);
        si[1].sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si[1].waitSemaphoreCount   = 1;
        si[1].pWaitSemaphores      = &job.waitSem;
        si[1].pWaitDstStageMask    = &waitStage;
        si[1].commandBufferCount   = 1;
        si[1].pCommandBuffers      = &cc;
        si[1].signalSemaphoreCount = 1;
        si[1].pSignalSemaphores    = &signal;
        n                          = 2;
    }
    {
        std::lock_guard<std::mutex> qlk(queueMutex());
        sr = vkQueueSubmit(_graphicsQueue, n, si, job.fence);
    }
    const auto t2 = std::chrono::steady_clock::now();
    pr            = VK_SUCCESS;
    if (haveImage && sr == VK_SUCCESS)
    {
        VkPresentInfoKHR pi{};
        pi.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores    = &signal;
        pi.swapchainCount     = 1;
        pi.pSwapchains        = &_swapchain;
        pi.pImageIndices      = &img;
        PresentIdChain pc;
        attachPresentId(pi, pc, job.presentId);
        {
            std::lock_guard<std::mutex> qlk(queueMutex());
            pr = vkQueuePresentKHR(_presentQueue, &pi);
        }
        presentDone(pr, job.presentId, job.frame);
        if (pr == VK_SUBOPTIMAL_KHR)
            pr = VK_SUCCESS;
        // the next slot's image now (its acquire semaphore free once that slot's previous frame is done)
        if (pr == VK_SUCCESS && _offPreAcquire)
        {
            const int next = (job.slot + 1) % MAX_FRAMES_IN_FLIGHT;
            VkFence nf     = _inFlightFences[next];
            vkWaitForFences(_device, 1, &nf, VK_TRUE, UINT64_MAX);
            _offPreResult = vkAcquireNextImageKHR(_device, _swapchain, UINT64_MAX, _presentCompleteSemaphores[next],
                                                  VK_NULL_HANDLE, &_offPreImage);
            _offPreSlot   = next;
            _offPreValid  = true;
        }
    }
    else
        presentDone(VK_ERROR_OUT_OF_DATE_KHR, job.presentId, job.frame);   // (not presented)
    if (_gpuTiming)
    {
        const auto t3 = std::chrono::steady_clock::now();
        g_axAcquireMsSum += std::chrono::duration<double, std::milli>(t1 - t0).count();
        g_axSubmitMsSum += std::chrono::duration<double, std::milli>(t2 - t1).count();
        g_axPresentMsSum += std::chrono::duration<double, std::milli>(t3 - t2).count();
    }
}

void RenderContextImpl::presentLoop()
{
#if defined(__linux__) && !defined(__ANDROID__)
    ax::g_axPresentThreadNative = (uint64_t)pthread_self();   // (OpenDash's sampling profiler: OPENDASH_PROFILE_RT=2)
#endif
#ifdef _WIN32
    // AX_VK_WORKER_MASK=<hex>: the present worker's logical processors; AX_VK_WORKER_IDEAL=<n>: its ideal processor
    // (OpenDash AppDelegate odPinThreads: its own core, free to move across the cores sharing that L3)
    if (const char* m = std::getenv("AX_VK_WORKER_MASK"))
        SetThreadAffinityMask(GetCurrentThread(), static_cast<DWORD_PTR>(std::strtoull(m, nullptr, 16)));
    if (const char* i = std::getenv("AX_VK_WORKER_IDEAL"))
        SetThreadIdealProcessor(GetCurrentThread(), static_cast<DWORD>(std::strtoul(i, nullptr, 10)));
#endif
    std::unique_lock<std::mutex> lk(_presentMutex);
    for (;;)
    {
        // (pinned to a core of its own: spin a little before sleeping - a condition-variable wake costs tens of us)
        if (_presentSpin && !_presentPending && !_presentQuit)
        {
            lk.unlock();
            const auto t0 = std::chrono::steady_clock::now();
            for (unsigned n = 0; !_presentPendingA.load(std::memory_order_acquire) && !_presentQuitA.load(std::memory_order_relaxed); n++)
            {
                YieldProcessor();
                if ((n & 1023) == 1023 && std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(2))
                    break;
            }
            lk.lock();
        }
        _presentCv.wait(lk, [this] { return _presentPending || _presentQuit; });
        if (!_presentPending)
            return;
#ifdef _WIN32
        if (_dxgi && !_dxQueue.empty())
        {
            // (the DXGI present queue: the frame was submitted by endFrame - only its present here)
            const DxPresent dp = _dxQueue.front();
            lk.unlock();
            const auto p0 = std::chrono::steady_clock::now();
            dxgiPresent(dp.slot, dp.frame);
            if (_gpuTiming)
                g_axPresentMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p0).count();
            lk.lock();
            _dxQueue.pop_front();
            if (_dxQueue.empty())
            {
                _presentPending = false;
                _presentPendingA.store(false, std::memory_order_release);
            }
            _presentCv.notify_all();
            continue;
        }
#endif
        const PresentJob job = _presentJob;
        lk.unlock();
        if (_offscreen)
        {
            VkResult sr, pr, ar = VK_SUCCESS;
#ifdef _WIN32
            if (_dxgi)
                runDxgiJob(job, sr, pr, true);
            else
#endif
            runOffscreenJob(job, sr, pr, ar);
            lk.lock();
            _submitResult   = sr;
            _presentResult  = pr;
            _acquireResult  = ar;
            _presentPending = false;
            _presentPendingA.store(false, std::memory_order_release);
            _presentCv.notify_all();
            continue;
        }
        // submit, present, then acquire the NEXT frame's image (after that slot's fence: its acquire semaphore must have no
        // pending wait), all while the main thread runs the next frame's logic
        const VkPipelineStageFlags waitStage{VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        VkSubmitInfo si{};
        si.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount   = 1;
        si.pCommandBuffers      = &job.cmd;
        si.waitSemaphoreCount   = 1;
        si.pWaitSemaphores      = &job.waitSem;
        si.pWaitDstStageMask    = &waitStage;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores    = &job.signalSem;
        VkPresentInfoKHR pi{};
        pi.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores    = &job.signalSem;
        pi.swapchainCount     = 1;
        pi.pSwapchains        = &_swapchain;
        pi.pImageIndices      = &job.image;
        PresentIdChain pc;
        attachPresentId(pi, pc, job.presentId);
        VkResult sr, pr, ar = VK_SUCCESS;
        bool acquired = false;
        uint32_t img  = 0;
        const auto t0 = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> qlk(queueMutex());
            sr = vkQueueSubmit(_graphicsQueue, 1, &si, job.fence);
        }
        const auto t1 = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> qlk(queueMutex());
            pr = vkQueuePresentKHR(_presentQueue, &pi);
        }
        presentDone(pr, job.presentId, job.frame);
        const auto t2 = std::chrono::steady_clock::now();
        if (_preAcquire && sr == VK_SUCCESS && (pr == VK_SUCCESS || pr == VK_SUBOPTIMAL_KHR))
        {
            VkFence nf = job.nextFence;
            vkWaitForFences(_device, 1, &nf, VK_TRUE, UINT64_MAX);
            if (_gpuTiming)
                g_axWorkerFenceMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t2).count();
            ar       = vkAcquireNextImageKHR(_device, _swapchain, UINT64_MAX, job.nextSem, VK_NULL_HANDLE, &img);
            acquired = true;
        }
        const auto t3 = std::chrono::steady_clock::now();
        if (_gpuTiming)
        {
            g_axSubmitMsSum += std::chrono::duration<double, std::milli>(t1 - t0).count();
            g_axPresentMsSum += std::chrono::duration<double, std::milli>(t2 - t1).count();
            g_axAcquireMsSum += std::chrono::duration<double, std::milli>(t3 - t2).count();
        }
        lk.lock();
        _submitResult  = sr;
        _presentResult = pr;
        if (acquired)
        {
            _preValid  = true;
            _preResult = ar;
            _preImage  = img;
        }
        _presentPending = false;
        _presentPendingA.store(false, std::memory_order_release);
        _presentCv.notify_all();
    }
}

void RenderContextImpl::drainPresent()
{
    if (!_asyncPresent)
        return;
    VkResult vr, sr, ar;
    {
        const auto d0 = std::chrono::steady_clock::now();
        // (spin first: the worker is usually about to finish. AX_VK_DRAIN_SPIN_US = how long, default 2000; Android 200,
        // as Adreno's present blocks until the GPU is done and a long spin heats and throttles the phone)
        static const auto spinFor = std::chrono::microseconds([] {
            const char* e = std::getenv("AX_VK_DRAIN_SPIN_US");
#if defined(__ANDROID__)
            return e ? std::atoi(e) : 200;
#else
            return e ? std::atoi(e) : 2000;
#endif
        }());
        for (unsigned n = 0; _presentPendingA.load(std::memory_order_acquire); n++)
        {
            YieldProcessor();
            if ((n & 1023) == 1023 && std::chrono::steady_clock::now() - d0 > spinFor)
                break;
        }
        std::unique_lock<std::mutex> lk(_presentMutex);
        _presentCv.wait(lk, [this] { return !_presentPending; });
        if (_gpuTiming)
            g_axDrainMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - d0).count();
        vr             = _presentResult;
        sr             = _submitResult;
        ar             = _acquireResult;
        _presentResult = VK_SUCCESS;
        _submitResult  = VK_SUCCESS;
        _acquireResult = VK_SUCCESS;
    }
    AXASSERT(sr == VK_SUCCESS, "vkQueueSubmit failed");
    if (ar != VK_SUCCESS)
        handleSwapchainResult(ar, SwapchainOp::Acquire, 0);
    else if (vr != VK_SUCCESS)
        handleSwapchainResult(vr, SwapchainOp::Present, 0);
}

RenderContextImpl::~RenderContextImpl()
{
    if (_presentThread.joinable())
    {
        drainPresent();
        {
            std::lock_guard<std::mutex> lk(_presentMutex);
            _presentQuit = true;
            _presentQuitA.store(true);
        }
        _presentCv.notify_all();
        _presentThread.join();
    }
    if (_pwThread.joinable())
    {
        {
            std::lock_guard<std::mutex> lk(_pwMutex);
            _pwQuit = true;
        }
        _pwCv.notify_all();
        _pwDoneCv.notify_all();
        _pwThread.join();
    }
    std::unique_lock<std::mutex> qlk(queueMutex());
    vkDeviceWaitIdle(_device);
    vkQueueWaitIdle(_presentQueue);
#ifdef _WIN32
    if (_dxgi)
    {
        // (its views name the imported images). cleanupResources -> waitForGPU takes queueMutex itself: holding it here
        // threw resource_deadlock_would_occur out of this destructor = abort at exit. The present threads are joined above.
        qlk.unlock();
        _screenRT->cleanupResources();
        qlk.lock();
    }
#endif
    destroyOffscreenImages(_offImages);
#ifdef _WIN32
    dxgiDestroy();
#endif
    if (_copyPool != VK_NULL_HANDLE)
        vkDestroyCommandPool(_device, _copyPool, nullptr);

    for (auto& descriptorStates : _inFlightDescriptorStates)
    {
        _renderPipeline->recycleDescriptorStates(descriptorStates, false);
        descriptorStates.clear();
    }

    // (the last release runs RenderTargetImpl::cleanupResources -> waitForGPU, which takes queueMutex itself: the same
    // resource_deadlock_would_occur abort at exit as above)
    qlk.unlock();
    AX_SAFE_RELEASE_NULL(_screenRT);
    // (destroyStaleResources takes queueMutex itself too: called with it held = the same abort at exit)
    _driver->destroyStaleResources();
    // (~RenderPipelineImpl takes queueMutex itself for its vkDeviceWaitIdle: released with it held, glibc's mutex waited
    // on itself for good - the Linux build froze on exit; MSVC throws there instead)
    AX_SAFE_RELEASE_NULL(_renderPipeline);
    qlk.lock();

    destroyUniformRingBuffers();

    destroySemphores(_renderFinishedSemaphores, _device);
    destroySemphores(_presentCompleteSemaphores, _device);

    for (auto fence : _inFlightFences)
        vkDestroyFence(_device, fence, nullptr);
    _inFlightFences.fill({});
    vkFreeCommandBuffers(_device, _commandPool, static_cast<uint32_t>(_commandBuffers.size()), _commandBuffers.data());
    _commandBuffers.fill(VK_NULL_HANDLE);

    if (_commandPool)
    {
        vkDestroyCommandPool(_device, _commandPool, nullptr);
        _commandPool = VK_NULL_HANDLE;
    }

    if (_swapchain != VK_NULL_HANDLE)
        vkDestroySwapchainKHR(_device, _swapchain, nullptr);

    _swapchainImages.clear();
}

// Create per-frame uniform ring buffers with persistent mapping
void RenderContextImpl::createUniformRingBuffers(std::size_t capacityBytes)
{
    g_axDescEpoch.fetch_add(1, std::memory_order_relaxed);   // (cached descriptor sets name the old rings)
    // Query minUniformBufferOffsetAlignment from physical device limits

    auto device = _driver->getDevice();

    VkMemoryPriorityAllocateInfoEXT priorityInfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_PRIORITY_ALLOCATE_INFO_EXT, .pNext = nullptr, .priority = 1.0f};

    VkMemoryAllocateInfo mai{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    if (_driver->isMemoryPrioritySupported())
        mai.pNext = &priorityInfo;

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(_driver->getPhysical(), &props);
    std::size_t devAlign = std::max<std::size_t>(1, props.limits.minUniformBufferOffsetAlignment);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
    {
        UniformRingBuffer& ring = _uniformRings[i];
        ring.capacity           = capacityBytes;
        ring.align              = devAlign;

        // Create buffer
        VkBufferCreateInfo bci{};
        bci.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size        = ring.capacity;
        bci.usage       = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;  // descriptor updates will use (buffer, offset, range)
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkResult br     = vkCreateBuffer(device, &bci, nullptr, &ring.buffer);
        AXASSERT(br == VK_SUCCESS, "vkCreateBuffer (uniform ring) failed");

        // Allocate memory (HOST_VISIBLE | prefer COHERENT)
        VkMemoryRequirements memReq{};
        vkGetBufferMemoryRequirements(device, ring.buffer, &memReq);

        // (AX_VK_RING_BAR=1: the BAR heap first. Off by default: CPU writes of the owner tables across PCIe cost more than
        // the GPU's reads from system memory; otherwise the first host-visible type.)
        uint32_t typeIndex = UINT32_MAX;
        {
            static const bool host = [] {
                const char* r = std::getenv("AX_VK_RING_BAR");
                return !(r && r[0] == '1');
            }();
            VkPhysicalDeviceMemoryProperties mp{};
            vkGetPhysicalDeviceMemoryProperties(_driver->getPhysical(), &mp);
            const VkMemoryPropertyFlags want =
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            for (uint32_t t = 0; !host && t < mp.memoryTypeCount; t++)
                if ((memReq.memoryTypeBits & (1u << t)) && (mp.memoryTypes[t].propertyFlags & want) == want &&
                    mp.memoryHeaps[mp.memoryTypes[t].heapIndex].size >= 8 * memReq.size)
                {
                    typeIndex = t;
                    break;
                }
        }
        if (typeIndex == UINT32_MAX)
            typeIndex = _driver->findMemoryType(
                memReq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        mai.allocationSize  = memReq.size;
        mai.memoryTypeIndex = typeIndex;

        VkResult ar = vkAllocateMemory(device, &mai, nullptr, &ring.memory);
        if (ar != VK_SUCCESS)   // (the BAR heap full: the first host-visible type)
        {
            mai.memoryTypeIndex = _driver->findMemoryType(
                memReq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            ar = vkAllocateMemory(device, &mai, nullptr, &ring.memory);
        }
        AXASSERT(ar == VK_SUCCESS, "vkAllocateMemory (uniform ring) failed");

        VkResult brm = vkBindBufferMemory(device, ring.buffer, ring.memory, 0);
        AXASSERT(brm == VK_SUCCESS, "vkBindBufferMemory (uniform ring) failed");

        // Persistently map
        void* mapped = nullptr;
        VkResult mr  = vkMapMemory(device, ring.memory, 0, ring.capacity, 0, &mapped);
        AXASSERT(mr == VK_SUCCESS, "vkMapMemory (uniform ring) failed");
        ring.mapped     = static_cast<uint8_t*>(mapped);
        ring.writeHead  = 0;
        ring.isCoherent = true;  // we requested COHERENT, keep hint for flush decisions
    }
}

// Destroy per-frame uniform ring buffers
void RenderContextImpl::destroyUniformRingBuffers()
{
    auto device = _device;
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
    {
        UniformRingBuffer& ring = _uniformRings[i];
        if (ring.mapped)
        {
            vkUnmapMemory(device, ring.memory);
            ring.mapped = nullptr;
        }
        if (ring.buffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, ring.buffer, nullptr);
            ring.buffer = VK_NULL_HANDLE;
        }
        if (ring.memory != VK_NULL_HANDLE)
        {
            vkFreeMemory(device, ring.memory, nullptr);
            ring.memory = VK_NULL_HANDLE;
        }
    }
}

// Reset current frame ring buffer write head after its fence is signaled
void RenderContextImpl::resetUniformRingForCurrentFrame()
{
    _odArenaFrameStart[_frameIndex] = _odArenaHead;   // (OpenDash uniform arena: this slot's previous frame is done)
    UniformRingBuffer& ring = _uniformRings[_frameIndex];
    ring.writeHead          = 0;
}

// Allocate aligned slice from current frame's ring buffer
bool RenderContextImpl::dxQueueOn() const
{
    static const bool on = [] { const char* e = std::getenv("AX_DXGI_QUEUE"); return !(e && e[0] == '0'); }();
    return on;
}

bool RenderContextImpl::odArenaReady()
{
    if (_odArenaMap)
        return true;
    static const bool off = [] { const char* e = std::getenv("AX_VK_NOUNIFORMARENA"); return e && e[0] == '1'; }();
    if (off || _odArenaFailed)
        return false;
    _odArenaFailed = true;   // (until it is made)
    auto device = _driver->getDevice();
    VkBufferCreateInfo bci{};
    bci.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size        = kOdArenaSize;
    bci.usage       = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &bci, nullptr, &_odArenaBuf) != VK_SUCCESS)
        return false;
    VkMemoryRequirements memReq{};
    vkGetBufferMemoryRequirements(device, _odArenaBuf, &memReq);
    VkMemoryAllocateInfo mai{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize  = memReq.size;
    mai.memoryTypeIndex = UINT32_MAX;
    // (AX_VK_ARENA_BAR=1: device-local + host-visible first - the GPU reads the tables from its own memory; only changed
    // tables are written, across PCIe)
    if (const char* e = std::getenv("AX_VK_ARENA_BAR"); e && e[0] == '1')
    {
        VkPhysicalDeviceMemoryProperties mp{};
        vkGetPhysicalDeviceMemoryProperties(_driver->getPhysical(), &mp);
        const VkMemoryPropertyFlags want =
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (uint32_t t = 0; t < mp.memoryTypeCount; t++)
            if ((memReq.memoryTypeBits & (1u << t)) && (mp.memoryTypes[t].propertyFlags & want) == want &&
                mp.memoryHeaps[mp.memoryTypes[t].heapIndex].size >= 4 * memReq.size)
            {
                mai.memoryTypeIndex = t;
                break;
            }
    }
    if (mai.memoryTypeIndex == UINT32_MAX)
        mai.memoryTypeIndex = _driver->findMemoryType(memReq.memoryTypeBits,
                                                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    void* mapped = nullptr;
    if (vkAllocateMemory(device, &mai, nullptr, &_odArenaMem) != VK_SUCCESS ||
        vkBindBufferMemory(device, _odArenaBuf, _odArenaMem, 0) != VK_SUCCESS ||
        vkMapMemory(device, _odArenaMem, 0, kOdArenaSize, 0, &mapped) != VK_SUCCESS)
    {
        if (_odArenaMem)
            vkFreeMemory(device, _odArenaMem, nullptr);
        vkDestroyBuffer(device, _odArenaBuf, nullptr);
        _odArenaBuf = VK_NULL_HANDLE;
        _odArenaMem = VK_NULL_HANDLE;
        return false;
    }
    _odArenaMap    = static_cast<uint8_t*>(mapped);
    _odArenaHead   = 0;
    _odArenaFrameStart.fill(0);
    _odArenaFailed = false;
    g_axDescEpoch.fetch_add(1, std::memory_order_relaxed);
    return true;
}

RenderContextImpl::UniformSlice RenderContextImpl::allocateUniformSlice(std::size_t size, std::size_t span)
{
    UniformRingBuffer& ring = _uniformRings[_frameIndex];

    // Align allocation size to device requirement
    std::size_t aligned = (size + ring.align - 1) & ~(ring.align - 1);
    // (OpenDash: a block copied only up to its used bytes (odUsedUniformBytes) takes only those in the ring, but the
    // descriptor's range still spans the whole block, so that much must fit before the ring's end.)
    const std::size_t need = std::max(aligned, span);

    // Simple overflow check (can be replaced by grow or fallback)
    AXASSERT(ring.writeHead + need <= ring.capacity, "Uniform ring buffer overflow");
    // (OpenDash: the assert is compiled out in release - an overflowing frame wrote past the mapping and its last draws read
    // garbage uniforms: whole frames lost their foreground / HUD. Counted; the ring is sized well above any frame's need.)
    {
        if (ring.writeHead + aligned > g_axUniformPeak) g_axUniformPeak = ring.writeHead + aligned;
        if (ring.writeHead + need > ring.capacity)
        {
            g_axUniformOverflows++;
            ring.writeHead = 0;   // (reuses this frame's earliest slices: wrong uniforms for some draws, never out of bounds)
        }
    }

    UniformSlice s{};
    s.offset = ring.writeHead;
    s.size   = size;
    s.cpuPtr = ring.mapped + s.offset;

    ring.writeHead += aligned;
    return s;
}

void RenderContextImpl::createCommandBuffers()
{
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = _commandPool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = MAX_FRAMES_IN_FLIGHT;  // allocate all at once

    auto result = vkAllocateCommandBuffers(_device, &allocInfo, _commandBuffers.data());
    AXASSERT(result == VK_SUCCESS, "vkAllocateCommandBuffers failed");
}

bool RenderContextImpl::updateSurface(SurfaceHandle surface, uint32_t width, uint32_t height)
{
    if (width == _screenWidth && height == _screenHeight && surface == _surface)
        return true;

    _surface        = static_cast<VkSurfaceKHR>(surface);
    _screenWidth    = width;
    _screenHeight   = height;
    _swapchainDirty = true;
    return true;
}

void RenderContextImpl::recreateSwapchain()
{
#ifdef _WIN32
    if (_dxgi)
    {
        dxgiRecreate();
        return;
    }
#endif
    auto physical = _driver->getPhysical();

    // Query supported surface formats
    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, _surface, &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, _surface, &formatCount, formats.data());

    // Choose suitable surface format
    VkSurfaceFormatKHR surfaceFormat{.format = VK_FORMAT_UNDEFINED};
    PixelFormat pixelFormat{};
    int bestScore = -1;
    for (auto& sf : formats)
    {
        int score = 0;

        PixelFormat pf{};
        if (sf.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            if (sf.format == VK_FORMAT_R8G8B8A8_UNORM)
            {
                pf    = PixelFormat::RGBA8;
                score = 2;
            }
            else if (sf.format == VK_FORMAT_B8G8R8A8_UNORM)
            {
                pf    = PixelFormat::BGRA8;
                score = 1;
            }
        }
#if AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID
        // OpenDash: untagged output (HAL_DATASPACE_UNKNOWN) like GD's GLES surface; OPENDASH_VK_SRGB=1 = old tagging
        else if (sf.colorSpace == VK_COLOR_SPACE_PASS_THROUGH_EXT && sf.format == VK_FORMAT_R8G8B8A8_UNORM &&
                 !getenv("OPENDASH_VK_SRGB"))
        {
            pf    = PixelFormat::RGBA8;
            score = 3;
        }
#endif

        if (score > bestScore)
        {
            bestScore     = score;
            surfaceFormat = sf;
            pixelFormat   = pf;
        }
    }

    if (surfaceFormat.format == VK_FORMAT_UNDEFINED)
    {
        throw std::runtime_error(
            "No suitable surface format found (need R8G8B8A8_UNORM or B8G8R8A8_UNORM with SRGB nonlinear).");
    }

    // Query supported present modes
    uint32_t presentModeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical, _surface, &presentModeCount, nullptr);
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical, _surface, &presentModeCount, presentModes.data());

    VkPresentModeKHR chosenPresentMode = VK_PRESENT_MODE_FIFO_KHR;  // guaranteed

    // (OpenDash: on Android too - the choice was compiled out there, so a Vulkan phone build always presented FIFO =
    // the display's refresh rate, whatever the frame-rate target)
    auto& contextAttrs = Application::getContextAttrs();
    _presentVsync      = ax::presentVsyncWanted();   // (vsync, or Draw Divide's FIFO frames)
    if (!_presentVsync)
    {
        // OpenDash: IMMEDIATE / MAILBOX, never the FIFO fallback - many drivers offer no MAILBOX for a windowed surface, and
        // FIFO silently capped an unlocked frame rate at the monitor's refresh rate.
        bool mailbox = false, immediate = false;
        for (auto& pm : presentModes)
        {
            mailbox |= pm == VK_PRESENT_MODE_MAILBOX_KHR;
            immediate |= pm == VK_PRESENT_MODE_IMMEDIATE_KHR;
        }
        // (IMMEDIATE first: GD's vsync-off frame goes out as soon as it is drawn, tearing; a MAILBOX frame waits for the
        // next refresh - measured at 60 fps: 9.7 ms present -> screen. AX_VK_PREFER_MAILBOX=1 = the old order.)
        const char* pm = std::getenv("AX_VK_PREFER_MAILBOX");
        if (immediate && !(pm && pm[0] == '1'))
            chosenPresentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (mailbox)
            chosenPresentMode = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (immediate)
            chosenPresentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    if (const char* pmLog = std::getenv("OPENDASH_PRESENTLOG"))
    {
        if (FILE* f = std::fopen(pmLog, "a"))
        {
            std::fprintf(f, "vsync %d chosen %d available", (int)contextAttrs.vsync, (int)chosenPresentMode);
            for (auto& pm : presentModes) std::fprintf(f, " %d", (int)pm);
            std::fprintf(f, "\n");
            std::fclose(f);
        }
    }

    // Query surface capabilities
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, _surface, &caps);

    VkSurfaceTransformFlagBitsKHR preTransform = caps.currentTransform;
#if defined(__ANDROID__)
    if (caps.currentTransform & VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
        caps.currentTransform & VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)
    {
        preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    }
#endif

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)
    {
        extent.width  = _screenWidth;
        extent.height = _screenHeight;
    }
    if (extent.width == 0 || extent.height == 0)
    {
        AXLOGE("axmol: Failed to create swapchain: extent width/height is 0");
    }

    const auto maxImageCount = caps.maxImageCount == 0 ? (std::numeric_limits<uint32_t>::max)() : caps.maxImageCount;
    // OpenDash: AX_VK_SWAPCHAIN_IMAGES overrides the image count (more images = the acquire waits less for the GPU / display)
    uint32_t wantImages = kPreferredSwapchainImageCount;
    // (vsync: every image beyond the shown and drawn ones is a frame of input latency; FIFO also when vsync is off but the
    // surface offers nothing else, as on many Android phones)
    _presentFifo = chosenPresentMode == VK_PRESENT_MODE_FIFO_KHR || chosenPresentMode == VK_PRESENT_MODE_FIFO_RELAXED_KHR;
    if (_presentFifo)
        wantImages = 3;
    if (const char* e = std::getenv("AX_VK_SWAPCHAIN_IMAGES"); e && std::atoi(e) > 0)
        wantImages = static_cast<uint32_t>(std::atoi(e));
    auto preferredImageCount = std::clamp(wantImages, caps.minImageCount, maxImageCount);
    AXLOGI("Creating swapchain: {}x{}, format={}, presentMode={}, preferredImageCount={}", extent.width, extent.height,
           static_cast<int>(surfaceFormat.format), static_cast<int>(chosenPresentMode), preferredImageCount);

    // (the present-wait thread keeps off the swapchain while it is replaced; the old one's ids count as shown)
    std::unique_lock<std::mutex> pwSwapLock(_pwSwapMutex);
    {
        std::lock_guard<std::mutex> lk(_pwMutex);
        _pwQueue.clear();
        _pwDisplayed = _presentIdNext;
    }
    _pwDoneCv.notify_all();

    // present wait 2 is a per-surface capability
    int presentWaitMode = _driver->presentWaitVersion();
    if (presentWaitMode == 2)
    {
        VkPhysicalDeviceSurfaceInfo2KHR si2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR};
        si2.surface = _surface;
        VkSurfaceCapabilitiesPresentWait2KHR w2{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_WAIT_2_KHR};
        VkSurfaceCapabilitiesPresentId2KHR id2{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_ID_2_KHR};
        w2.pNext = &id2;
        VkSurfaceCapabilities2KHR c2{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR};
        c2.pNext = &w2;
        if (vkGetPhysicalDeviceSurfaceCapabilities2KHR == nullptr ||
            vkGetPhysicalDeviceSurfaceCapabilities2KHR(physical, &si2, &c2) != VK_SUCCESS || !w2.presentWait2Supported ||
            !id2.presentId2Supported)
            presentWaitMode = 0;
    }
    _earlyAcquire = presentWaitMode == 0 && _presentFifo && !std::getenv("AX_VK_NO_EARLY_ACQUIRE");

    // Destroy old swapchain and swapchain images if exists
    if (_swapchain != VK_NULL_HANDLE)
    {
        drainPresent();
        _preValid    = false;  // (an image the worker acquired from the old swapchain)
        _offPreValid = false;
        {
            std::lock_guard<std::mutex> qlk(queueMutex());
            vkQueueWaitIdle(_presentQueue);
        }

        // destroy semaphores
        if (!_renderFinishedSemaphores.empty())
            destroySemphores(_renderFinishedSemaphores, _device);
        if (!_presentCompleteSemaphores.empty())
            destroySemphores(_presentCompleteSemaphores, _device);

        // destroy imageviews, pipelines and other resources
        _screenRT->cleanupResources();
        _driver->destroyStaleResources();

        // destroy swapchain
        vkDestroySwapchainKHR(_device, _swapchain, nullptr);
        _swapchain = VK_NULL_HANDLE;

        _swapchainImages.clear();
    }
    _driver->destroyRetiredSurfaces();   // (the swapchain on a replaced surface is gone now)

    // Create new swapchain
    VkSwapchainCreateInfoKHR scInfo{};
    scInfo.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    scInfo.surface          = _surface;
    scInfo.minImageCount    = preferredImageCount;
    scInfo.imageFormat      = surfaceFormat.format;
    scInfo.imageColorSpace  = surfaceFormat.colorSpace;
    scInfo.imageExtent      = extent;
    scInfo.imageArrayLayers = 1;
    // VK_IMAGE_USAGE_TRANSFER_SRC_BIT: Allows use as a blit source (for readPixels)
    scInfo.imageUsage       = SWAPCHAIN_IMAGE_USAGE_FLAGS | (_offscreen ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0u);
    scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    scInfo.preTransform     = preTransform;
    scInfo.compositeAlpha   = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    scInfo.presentMode      = chosenPresentMode;
    scInfo.clipped          = VK_TRUE;
    scInfo.oldSwapchain     = VK_NULL_HANDLE;
    if (presentWaitMode == 2)
        scInfo.flags |= VK_SWAPCHAIN_CREATE_PRESENT_ID_2_BIT_KHR | VK_SWAPCHAIN_CREATE_PRESENT_WAIT_2_BIT_KHR;

    VkResult vr = vkCreateSwapchainKHR(_device, &scInfo, nullptr, &_swapchain);
    if (vr != VK_SUCCESS)
    {
        AXLOGE("Failed to create swapchain: {}", (unsigned)vr);
        _swapchain = VK_NULL_HANDLE;
        _lastError = vr;
        _presentWaitMode = 0;
        return;
    }
    _presentWaitMode = presentWaitMode;
    ax::g_axFrameLatencyFeedback = presentWaitMode != 0;

    // Retrieve swapchain images
    uint32_t swapImageCount{1};
    vkGetSwapchainImagesKHR(_device, _swapchain, &swapImageCount, nullptr);
    AXLOGI("vkGetSwapchainImagesKHR returned {} images", swapImageCount);

    _swapchainImages.resize(swapImageCount);
    if (latprobe::on())
    {
        char line[160];
        std::snprintf(line, sizeof(line), "swapchain images %u presentMode %d presentWait %d maxQueued %d/%d earlyAcquire %d",
                      swapImageCount, (int)chosenPresentMode, _presentWaitMode, _maxQueuedVsync, _maxQueuedFree,
                      (int)_earlyAcquire);
        latprobe::note(line);
    }
    vkGetSwapchainImagesKHR(_device, _swapchain, &swapImageCount, _swapchainImages.data());

    if (_offscreen)
    {
        // (the device is idle here: recreateSwapchain runs after vkDeviceWaitIdle, or at start-up)
        auto old = std::move(_offImages);
        _offImages.clear();
        _offExtent = extent;
        tlx::pod_vector<VkImage> imgs;
        for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
        {
            VkImageCreateInfo ici{};
            ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
            ici.imageType     = VK_IMAGE_TYPE_2D;
            ici.format        = surfaceFormat.format;
            ici.extent        = {extent.width, extent.height, 1};
            ici.mipLevels     = 1;
            ici.arrayLayers   = 1;
            ici.samples       = VK_SAMPLE_COUNT_1_BIT;
            ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
            ici.usage         = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
            ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            VmaAllocationCreateInfo aci{};
            aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            OffscreenImage oi{};
            VkResult r = vmaCreateImage(_driver->getVmaAllocator(), &ici, &aci, &oi.image, &oi.alloc, nullptr);
            VK_REQUIRE(r, "vmaCreateImage (offscreen frame) failed");
            _offImages.push_back(oi);
            imgs.push_back(oi.image);
        }
        _screenRT->rebuildSwapchainAttachments(imgs, extent, pixelFormat, surfaceFormat.format);
        destroyOffscreenImages(old);
    }
    else
        _screenRT->rebuildSwapchainAttachments(_swapchainImages, extent, pixelFormat, surfaceFormat.format);

    VkSemaphoreCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    _renderFinishedSemaphores.resize(swapImageCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < swapImageCount; ++i)
    {
        VkResult r = vkCreateSemaphore(_device, &sci, nullptr, &_renderFinishedSemaphores[i]);
        VK_REQUIRE(r, "vkCreateSemaphore failed");
    }

    _presentCompleteSemaphores.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
    {
        auto r = vkCreateSemaphore(_device, &sci, nullptr, &_presentCompleteSemaphores[i]);
        VK_REQUIRE(VK_SUCCESS, "vkCreateSemaphore failed");
    }

    // Sync screen size
    if (_screenWidth != extent.width || _screenHeight != extent.height)
    {
        _screenWidth  = extent.width;
        _screenHeight = extent.height;
    }

    // Resets some state
    _frameIndex     = 0;
    _imageIndex     = 0;
    _lastError      = VK_SUCCESS;
    _suboptimal     = false;
    _swapchainDirty = false;
}

void RenderContextImpl::setDepthStencilState(DepthStencilState* depthStencilState)
{
    _depthStencilState = static_cast<DepthStencilStateImpl*>(depthStencilState);
}

void RenderContextImpl::setRenderPipeline(RenderPipeline* renderPipeline)
{
    Object::assign(_renderPipeline, static_cast<RenderPipelineImpl*>(renderPipeline));
}

uint64_t RenderContextImpl::getCompletedFenceValue() const
{
    return _completedFenceValue;
}

bool RenderContextImpl::beginFrame()
{
    // OpenDash: with the present worker the drain and the image are needed only at the first render pass into the swapchain
    // (ensureAcquired); the synchronous path drains here. Vertical Sync applies live (GD toggleVerticalSync): new swapchain.
    if (ax::presentVsyncWanted() != _presentVsync) [[unlikely]]
        _swapchainDirty = true;
    if (!_asyncPresent || _swapchainDirty || _lastError)
        drainPresent();

    if (_swapchainDirty) [[unlikely]]
    {
        {
            std::lock_guard<std::mutex> qlk(queueMutex());
            vkDeviceWaitIdle(_device);
        }
        recreateSwapchain();
    }

    if (_lastError)
        return false;  // if error not cleared, skip frame

    // wait for previous frame to finish
    auto& currentFence = _inFlightFences[_frameIndex];
    if (_gpuFrameQueries)
    {
        const auto w0 = std::chrono::steady_clock::now();
        vkWaitForFences(_device, 1, &currentFence, VK_TRUE, UINT64_MAX);
        if (_gpuTiming)
            g_axFenceWaitMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - w0).count();
        // this slot's previous frame is complete: its two timestamps
        if (_gpuQueryValid[_frameIndex])
        {
            uint64_t ts[2]{};
            if (vkGetQueryPoolResults(_device, _gpuQueryPool, _frameIndex * 2, 2, sizeof(ts), ts, sizeof(uint64_t),
                                      VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            {
                const double ms = double(ts[1] - ts[0]) * _gpuTimestampPeriod * 1e-6;
                ax::g_axGpuFrameSec = ms * 1e-3;
                if (_gpuTiming)
                {
                    g_axGpuMsSum += ms;
                    g_axGpuFrames++;
                }
            }
        }
    }
    else
        vkWaitForFences(_device, 1, &currentFence, VK_TRUE, UINT64_MAX);
    if (odgpudraws::s_pool && odgpudraws::s_slots[_frameIndex].valid)
    {
        auto& sl = odgpudraws::s_slots[_frameIndex];
        sl.valid = false;
        const uint32_t n = (uint32_t)sl.keys.size() + 1;
        std::vector<uint64_t> ts(n);
        if (sl.on && vkGetQueryPoolResults(_device, odgpudraws::s_pool, _frameIndex * odgpudraws::K, n, n * sizeof(uint64_t), ts.data(),
                                           sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
        {
            for (uint32_t i = 1; i < n; i++)
            {
                auto& e = odgpudraws::s_agg[sl.keys[i - 1]];
                e.first += double(ts[i] - ts[i - 1]) * odgpudraws::s_period * 1e-6;
                e.second++;
            }
            odgpudraws::s_frameMs += double(ts[n - 1] - ts[0]) * odgpudraws::s_period * 1e-6;
            odgpudraws::s_frames++;
        }
    }

    if (_asyncPresent)
    {
        _needAcquire = !_offscreen;   // (the fence is reset right before the submit: a skipped frame leaves it signaled)
    }
    else
    {
        if (!acquireImage())
            return false;
        vkResetFences(_device, 1, &currentFence);
    }

    _completedFenceValue = currentFence.fenceValue;
    _driver->processDisposalQueue(_completedFenceValue);

    currentFence.fenceValue = ++_frameFenceValue;

    // Reset uniform ring write head for this frame
    resetUniformRingForCurrentFrame();

    _inFrame = true;

    _currentCmdBuffer = _commandBuffers[_frameIndex];
    vkResetCommandBuffer(_currentCmdBuffer, 0);

    auto& descriptorStates = _inFlightDescriptorStates[_frameIndex];
    _renderPipeline->recycleDescriptorStates(descriptorStates, true);
    descriptorStates.clear();

    VkCommandBufferBeginInfo const binfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VkResult vr = vkBeginCommandBuffer(_currentCmdBuffer, &binfo);
    AXASSERT(vr == VK_SUCCESS, "vkBeginCommandBuffer failed");
    _boundVB        = VK_NULL_HANDLE;   // (a new command buffer: nothing bound)
    _boundIB        = VK_NULL_HANDLE;
    _boundInstanced = false;

    if (odgpudraws::s_pool)
    {
        auto& sl = odgpudraws::s_slots[_frameIndex];
        sl.keys.clear();
        sl.valid = true;
        sl.on    = g_axGpuDrawsOn;
        vkCmdResetQueryPool(_currentCmdBuffer, odgpudraws::s_pool, _frameIndex * odgpudraws::K, odgpudraws::K);
        vkCmdWriteTimestamp(_currentCmdBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, odgpudraws::s_pool, _frameIndex * odgpudraws::K);
    }
    if (_gpuFrameQueries)
    {
        vkCmdResetQueryPool(_currentCmdBuffer, _gpuQueryPool, _frameIndex * 2, 2);
        vkCmdWriteTimestamp(_currentCmdBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, _gpuQueryPool, _frameIndex * 2);
    }
    if (::ax::odvk::g_preFrame)
    {
        ::ax::odvk::g_preFrame(odvkCtx());
        odvkForget();
    }

    return true;
}

// the frame's swapchain image: the one the present worker acquired right after the previous present, else acquired here
bool RenderContextImpl::acquireImage()
{
    VkResult result;
    if (_preValid)
    {
        _preValid   = false;
        result      = _preResult;
        _imageIndex = _preImage;
    }
    else
    {
        const auto a0 = std::chrono::steady_clock::now();
        result = vkAcquireNextImageKHR(_device, _swapchain, UINT64_MAX, _presentCompleteSemaphores[_frameIndex],
                                       VK_NULL_HANDLE, &_imageIndex);
        if (_gpuTiming)
            g_axAcquireMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a0).count();
    }
    if (!handleSwapchainResult(result, SwapchainOp::Acquire, _frameIndex))
        return false;
    AXASSERT(_imageIndex < static_cast<uint32_t>(_swapchainImages.size()), "swapchain image index out of range!");
    return true;
}

// async present: first use of the swapchain this frame (previous worker job done, image acquired). On failure the rest of the
// frame records into the last image and is dropped at endFrame (no submit); the next beginFrame recreates the swapchain.
void RenderContextImpl::ensureAcquired()
{
    if (!_needAcquire)
        return;
    _needAcquire = false;
    drainPresent();
    if (_swapchainDirty || _lastError || !acquireImage())
        _frameSkipped = true;
}

// OpenDash: endRenderPass only marks the pass closable; the next beginRenderPass on the same target without a clear continues
// it (a different target, a clear or the frame end really ends it). AX_VK_NO_PASS_MERGE=1 = one pass per command.
void RenderContextImpl::closeOpenPass()
{
    if (!_passOpen)
        return;
    _passOpen = false;
    static_cast<RenderTargetImpl*>(_openRT)->endRenderPass(_currentCmdBuffer);
    _openRT = nullptr;
}

void RenderContextImpl::beginRenderPass(RenderTarget* renderTarget, const RenderPassDesc& renderPassDesc)
{
    assert(_inFrame);
    auto rtImpl = static_cast<RenderTargetImpl*>(renderTarget);
    if (_passOpen)
    {
        if (renderTarget == _openRT && renderPassDesc.flags.clear == TargetBufferFlags::NONE)
        {
            _passOpen  = false;   // (open again: the commands that follow record into the same pass)
            _currentRT = renderTarget;
            g_axMergedPasses++;
            return;
        }
        closeOpenPass();
    }
    if (rtImpl->isDefaultRenderTarget())
    {
        if (!_offscreen)
            ensureAcquired();
        g_axScreenPasses++;
    }
    else
        g_axOffscreenPasses++;

    _currentRT = renderTarget;

    // Cache target size from first color attachment
    auto colorAttachment = rtImpl->getColorAttachment(0);
    _renderTargetWidth   = colorAttachment->getDesc().width;
    _renderTargetHeight  = colorAttachment->getDesc().height;

    // Delegate to RenderTargetImplVK: it will select/create VkRenderPass and VkFramebuffer
    const uint32_t attachmentIndex = (_offscreen && rtImpl->isDefaultRenderTarget()) ? static_cast<uint32_t>(_frameIndex) : _imageIndex;
    rtImpl->beginRenderPass(_currentCmdBuffer, renderPassDesc, _renderTargetWidth, _renderTargetHeight, attachmentIndex);
}

void RenderContextImpl::endRenderPass()
{
    static const bool noMerge = [] {
        const char* e = std::getenv("AX_VK_NO_PASS_MERGE");
        return e && e[0] == '1';
    }();
    if (noMerge)
        static_cast<RenderTargetImpl*>(_currentRT)->endRenderPass(_currentCmdBuffer);
    else
    {
        _passOpen = true;
        _openRT   = _currentRT;
    }

    // Reset state cache
    _programState  = nullptr;
    _vertexLayout  = nullptr;
    _boundPipeline = VK_NULL_HANDLE;

    // OpenDash: the buffers are not retained (like _programState): the command owns them until its draw is recorded and the
    // GPU's use is kept by their fence values (setLastFenceValue); retain / release atomics were costly on shared cache lines.
    _indexBuffer    = nullptr;
    _vertexBuffer   = nullptr;
    _instanceBuffer = nullptr;
}

void RenderContextImpl::endFrame()
{
    closeOpenPass();
    if (!_offscreen)
        ensureAcquired();   // (a frame without a screen pass still presents)
    if (_gpuFrameQueries)
    {
        vkCmdWriteTimestamp(_currentCmdBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, _gpuQueryPool, _frameIndex * 2 + 1);
        _gpuQueryValid[_frameIndex] = true;
    }
    VkResult vr = vkEndCommandBuffer(_currentCmdBuffer);
    AXASSERT(vr == VK_SUCCESS, "vkEndCommandBuffer failed");

    // If non-coherent, flush written uniform range before submit (optional)
    {
        UniformRingBuffer& ring = _uniformRings[_frameIndex];
        if (!ring.isCoherent && ring.writeHead > 0)
        {
            VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
            range.memory = ring.memory;
            range.offset = 0;
            range.size   = ring.writeHead;
            vkFlushMappedMemoryRanges(_device, 1, &range);
        }
    }

#ifdef _WIN32
    if (_offscreen && _dxgi && _postFrameOps.empty() && dxQueueOn())
    {
        // (the DXGI present queue: the frame submitted here, its present queued - waits only while two are queued)
        {
            std::unique_lock<std::mutex> lk(_presentMutex);
            _presentCv.wait(lk, [this] { return _dxQueue.size() < 2 && (_dxQueue.size() > 0 || !_presentPending); });
        }
        if (_submitResult != VK_SUCCESS || _presentResult != VK_SUCCESS)
            drainPresent();   // (a result to handle from an older job)
        vkResetFences(_device, 1, &_inFlightFences[_frameIndex]);
        PresentJob job{};
        job.cmd   = _currentCmdBuffer;
        job.fence = _inFlightFences[_frameIndex];
        job.slot  = _frameIndex;
        job.frame = latprobe::g_frame.load(std::memory_order_relaxed);
        VkResult sr = VK_SUCCESS, pr = VK_SUCCESS;
        runDxgiJob(job, sr, pr, true, false);   // (the submit with the keyed-mutex hand-off; the present is queued)
        AXASSERT(sr == VK_SUCCESS, "vkQueueSubmit failed");
        {
            std::lock_guard<std::mutex> lk(_presentMutex);
            _dxQueue.push_back({job.slot, job.frame});
            _presentPending = true;
            _presentPendingA.store(true, std::memory_order_release);
        }
        _presentCv.notify_all();
        _frameIndex = (_frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;
        _driver->setFrameIndex(_frameIndex);
        _inFrame = false;
        return;
    }
#endif
    if (_offscreen)
    {
        drainPresent();   // (the previous frame's job: the worker takes one at a time - and its pre-acquire waited on
                          // this slot's fence, so the reset comes after it)
        vkResetFences(_device, 1, &_inFlightFences[_frameIndex]);
        PresentJob job{};
        job.cmd     = _currentCmdBuffer;
        job.waitSem = _dxgi ? VK_NULL_HANDLE : _presentCompleteSemaphores[_frameIndex];   // (signalled by the worker's acquire)
        job.fence   = _inFlightFences[_frameIndex];
        job.slot    = _frameIndex;
        job.presentId = _presentWaitMode ? ++_presentIdNext : 0;
        job.frame     = latprobe::g_frame.load(std::memory_order_relaxed);
        if (_postFrameOps.empty())
        {
            {
                std::lock_guard<std::mutex> lk(_presentMutex);
                _presentJob     = job;
                _presentPending = true;
                _presentPendingA.store(true, std::memory_order_release);
            }
            _presentCv.notify_all();
        }
        else
        {
            // a readback this frame: the job runs here, then the readback (of this slot's frame image)
            VkResult sr, pr, ar = VK_SUCCESS;
#ifdef _WIN32
            if (_dxgi)
                runDxgiJob(job, sr, pr, false);
            else
#endif
            runOffscreenJob(job, sr, pr, ar);
            AXASSERT(sr == VK_SUCCESS, "vkQueueSubmit failed");
            if (ar != VK_SUCCESS)
                handleSwapchainResult(ar, SwapchainOp::Acquire, _frameIndex);
            else if (pr != VK_SUCCESS)
                handleSwapchainResult(pr, SwapchainOp::Present, 0);
            for (auto& op : _postFrameOps)
                op();
            _postFrameOps.clear();
#ifdef _WIN32
            if (_dxgi)
                dxgiHandOver(job.slot, job.frame);
#endif
        }
        _frameIndex = (_frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;
        _driver->setFrameIndex(_frameIndex);
        _inFrame = false;
        return;
    }

    const VkPipelineStageFlags waitDestinationStageMask{VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};

    if (_frameSkipped) [[unlikely]]
    {
        // (the swapchain went away mid-frame: nothing submitted, the slot reused next frame)
        _frameSkipped = false;
        for (auto& op : _postFrameOps)
            op();
        _postFrameOps.clear();
        _inFrame = false;
        return;
    }
    if (_asyncPresent)
        vkResetFences(_device, 1, &_inFlightFences[_frameIndex]);

    // New render-finished semaphore from pool
    VkSemaphore submissionSemaphore = _renderFinishedSemaphores[_imageIndex];

    // OpenDash: submit + present + the next acquire on the worker (a readback this frame needs the submit done here)
    if (_asyncPresent && _postFrameOps.empty())
    {
        const int next = (_frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;
        {
            std::lock_guard<std::mutex> lk(_presentMutex);
            _presentJob.cmd       = _currentCmdBuffer;
            _presentJob.waitSem   = _presentCompleteSemaphores[_frameIndex];
            _presentJob.signalSem = submissionSemaphore;
            _presentJob.fence     = _inFlightFences[_frameIndex];
            _presentJob.image     = _imageIndex;
            _presentJob.nextFence = _inFlightFences[next];
            _presentJob.nextSem   = _presentCompleteSemaphores[next];
            _presentJob.presentId = _presentWaitMode ? ++_presentIdNext : 0;
            _presentJob.frame     = latprobe::g_frame.load(std::memory_order_relaxed);
            _presentPending       = true;
            _presentPendingA.store(true, std::memory_order_release);
        }
        _presentCv.notify_all();
        _frameIndex = next;
        _driver->setFrameIndex(_frameIndex);
        _inFrame = false;
        return;
    }
    drainPresent();

    VkSubmitInfo submitInfo{};
    submitInfo.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount   = 1;
    submitInfo.pCommandBuffers      = &_currentCmdBuffer;
    submitInfo.waitSemaphoreCount   = 1;
    submitInfo.pWaitSemaphores      = &_presentCompleteSemaphores[_frameIndex];
    submitInfo.pWaitDstStageMask    = &waitDestinationStageMask;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores    = &submissionSemaphore;

    {
        const auto s0 = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> qlk(queueMutex());
        vr = vkQueueSubmit(_graphicsQueue, 1, &submitInfo, _inFlightFences[_frameIndex]);
        if (_gpuTiming)
            g_axSubmitMsSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
    }
    AXASSERT(vr == VK_SUCCESS, "vkQueueSubmit failed");

    if (!_postFrameOps.empty())
    {
        for (auto& op : _postFrameOps)
            op();

        _postFrameOps.clear();
    }

    // Present: wait on render-finished semaphore
    VkPresentInfoKHR presentInfo{};
    presentInfo.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores    = &submissionSemaphore;
    presentInfo.swapchainCount     = 1;
    presentInfo.pSwapchains        = &_swapchain;
    presentInfo.pImageIndices      = &_imageIndex;
    PresentIdChain pc;
    const uint64_t presentId = _presentWaitMode ? ++_presentIdNext : 0;
    attachPresentId(presentInfo, pc, presentId);

    {
        std::lock_guard<std::mutex> qlk(queueMutex());
        vr = vkQueuePresentKHR(_presentQueue, &presentInfo);
    }
    presentDone(vr, presentId, latprobe::g_frame.load(std::memory_order_relaxed));
    handleSwapchainResult(vr, SwapchainOp::Present, 0);

    // Advance frame index for multi-frame-in-flight
    _frameIndex = (_frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;

    _driver->setFrameIndex(_frameIndex);

    _inFrame = false;
}

bool RenderContextImpl::handleSwapchainResult(VkResult result, SwapchainOp op, uint32_t frameIndex)
{
    if (result == VK_SUCCESS)
        return true;

    switch (result)
    {
    case VK_SUBOPTIMAL_KHR:
        if (!_suboptimal)
        {
            _suboptimal = true;
            if (op == SwapchainOp::Present)
                AXLOGW("axmol: vkQueuePresentKHR suboptimal swap chain.");
            else
                AXLOGW("axmol: vkAcquireNextImageKHR suboptimal swap chain.");
        }
        return true;

    case VK_ERROR_OUT_OF_DATE_KHR:
        if (op == SwapchainOp::Present)
        {
            AXLOGI("vkQueuePresentKHR: swapchain out of date when present");
        }
        else
        {
            AXLOGI("vkAcquireNextImageKHR: swapchain out of date");
        }
        _swapchainDirty = true;
        break;

    case VK_ERROR_SURFACE_LOST_KHR:
        if (op == SwapchainOp::Present)
        {
            AXLOGI("vkQueuePresentKHR: surface lost");
        }
        else
        {
            AXLOGI("vkAcquireNextImageKHR: surface lost");
        }
        _swapchainDirty = true;
        break;

    default:
        if (op == SwapchainOp::Present)
        {
            AXLOGE("axmol: vkQueuePresentKHR fail: {}", (unsigned int)result);
            AXASSERT(result && false, "vkQueuePresentKHR failed");
        }
        else
        {
            AXLOGE("axmol: vkAcquireNextImageKHR fail: {}", (unsigned int)result);
            AXASSERT(false, "vkAcquireNextImageKHR failed");
        }
        break;
    }
    _lastError = result;

    return false;
}

void RenderContextImpl::updateDepthStencilState(const DepthStencilDesc& desc)
{
    AXASSERT(_depthStencilState, "DepthStencilStateImpl not set");
    _depthStencilState->update(desc);
}

void RenderContextImpl::setViewport(int x, int y, unsigned int w, unsigned int h)
{
    if (w == 0 || h == 0)
        return;

    VkViewport vp{.minDepth = 0.0f, .maxDepth = 1.0f};

    vp.x      = static_cast<float>(x);
    vp.y      = static_cast<float>(y + h);
    vp.width  = static_cast<float>(w);
    vp.height = -static_cast<float>(h);

    if (vp != _cachedViewport)
    {
        _cachedViewport = vp;
        markDynamicStateDirty(DynamicStateBits::Viewport);
    }
}

void RenderContextImpl::setScissorRect(bool enabled, float x, float y, float width, float height)
{
    VkRect2D rect{};
    if (enabled)
    {
        const float rtW = static_cast<float>(_renderTargetWidth);
        const float rtH = static_cast<float>(_renderTargetHeight);

        // Clamp and normalize coordinates
        const int32_t minX = static_cast<int32_t>(std::clamp(x, 0.f, rtW));
        const int32_t minY = static_cast<int32_t>(std::clamp(y, 0.f, rtH));
        const int32_t maxX = static_cast<int32_t>(std::clamp(x + width, 0.f, rtW));
        const int32_t maxY = static_cast<int32_t>(std::clamp(y + height, 0.f, rtH));

        rect.offset.x      = minX;
        rect.offset.y      = static_cast<int32_t>(rtH) - maxY;  // filp Y
        rect.extent.width  = static_cast<uint32_t>((std::max)(0, maxX - minX));
        rect.extent.height = static_cast<uint32_t>((std::max)(0, maxY - minY));
    }
    else
    {
        rect.offset = {0, 0};
        rect.extent = {_renderTargetWidth, _renderTargetHeight};
    }

    if (_cachedScissor != rect)
    {
        _cachedScissor = rect;
        markDynamicStateDirty(DynamicStateBits::Scissor);
    }
}

void RenderContextImpl::setStencilReferenceValue(uint32_t value)
{
    if (value != _stencilReferenceValue)
    {
        RenderContext::setStencilReferenceValue(value);
        markDynamicStateDirty(DynamicStateBits::StencilRef);
    }
}

void RenderContextImpl::setCullMode(CullMode mode)
{
    VkCullModeFlags nativeMode{0};
    switch (mode)
    {
    case CullMode::NONE:
        nativeMode = VK_CULL_MODE_NONE;
        break;
    case CullMode::BACK:
        nativeMode = VK_CULL_MODE_BACK_BIT;
        break;
    case CullMode::FRONT:
        nativeMode = VK_CULL_MODE_FRONT_BIT;
        break;
    }

    if (_extendedDynamicState.cullMode != nativeMode)
    {
        _extendedDynamicState.cullMode = nativeMode;
        markExtendedDynamicStateDirty(ExtendedDynamicStateBits::CullMode);
    }
}

void RenderContextImpl::setWinding(Winding winding)
{
    VkFrontFace frontFace = VkFrontFace::VK_FRONT_FACE_MAX_ENUM;
    switch (winding)
    {
    case Winding::CLOCK_WISE:
        frontFace = VK_FRONT_FACE_CLOCKWISE;
        break;
    case Winding::COUNTER_CLOCK_WISE:
        frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        break;
    }

    if (_extendedDynamicState.frontFace != frontFace)
    {
        _extendedDynamicState.frontFace = frontFace;
        markExtendedDynamicStateDirty(ExtendedDynamicStateBits::FrontFace);
    }
}

void RenderContextImpl::markExtendedDynamicStateDirty(ExtendedDynamicStateBits bits) noexcept
{
    if (_driver->isExtendedDynamicStateSupported())
    {
        auto&& apply = [this, bits]<std::size_t... _Idx>(std::index_sequence<_Idx...>) {
            (bitmask::set(_inFlightExtendedDynamicDirtyBits[_Idx], bits), ...);
        };
        apply(std::make_index_sequence<MAX_FRAMES_IN_FLIGHT>{});
    }
}

void RenderContextImpl::setVertexBuffer(Buffer* buffer)
{
    if (!buffer || _vertexBuffer == buffer)
        return;
    _vertexBuffer = static_cast<BufferImpl*>(buffer);   // (not retained - see endRenderPass)
}

void RenderContextImpl::setIndexBuffer(Buffer* buffer)
{
    if (!buffer || _indexBuffer == buffer)
        return;
    _indexBuffer = static_cast<BufferImpl*>(buffer);   // (not retained - see endRenderPass)
}

void RenderContextImpl::setInstanceBuffer(Buffer* buffer)
{
    if (!buffer || _instanceBuffer == buffer)
        return;
    _instanceBuffer = static_cast<BufferImpl*>(buffer);   // (not retained - see endRenderPass)
}

void RenderContextImpl::updatePipelineState(const RenderTarget* rt,
                                            const PipelineDesc& desc,
                                            PrimitiveType primitiveType)
{
    auto primitiveTopology = toVkPrimitiveTopology(primitiveType);
    if (_extendedDynamicState.primitiveTopology != primitiveTopology)
    {
        _extendedDynamicState.primitiveTopology = primitiveTopology;
        markExtendedDynamicStateDirty(ExtendedDynamicStateBits::PrimitiveTopology);
    }

    RenderContext::updatePipelineState(rt, desc, primitiveType);
    AXASSERT(_renderPipeline, "RenderPipelineImpl not set");
    _renderPipeline->prepareUpdate(_depthStencilState);
    _renderPipeline->update(rt, desc, _extendedDynamicState);

    // Bind pipeline
    auto pipeline = _renderPipeline->getVkPipeline();
    if (_boundPipeline != pipeline)
    {
        vkCmdBindPipeline(_currentCmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        _boundPipeline = pipeline;
        bitmask::set(_inFlightDynamicDirtyBits[_frameIndex], PIPELINE_ALL_DYNAMIC_BITS);

        if (_driver->isExtendedDynamicStateSupported())
            bitmask::set(_inFlightExtendedDynamicDirtyBits[_frameIndex], PIPELINE_ALL_EXTENDED_DYNAMIC_BITS);
    }
}

void RenderContextImpl::applyPendingDynamicStates()
{
    // Viewport
    if (bitmask::any(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Viewport))
    {
        vkCmdSetViewport(_currentCmdBuffer, 0, 1, &_cachedViewport);
        bitmask::clear(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Viewport);
    }

    // Scissor
    if (bitmask::any(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Scissor))
    {
        vkCmdSetScissor(_currentCmdBuffer, 0, 1, &_cachedScissor);
        bitmask::clear(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Scissor);
    }

    // (debug, perf only: AX_VK_DBG_SCISSOR1=1 clips every draw to one pixel - the GPU time left is vertex / setup work)
    if (static const bool sc1 = std::getenv("AX_VK_DBG_SCISSOR1") != nullptr; sc1)
    {
        const VkRect2D one{{0, 0}, {1, 1}};
        vkCmdSetScissor(_currentCmdBuffer, 0, 1, &one);
    }

    // Stencil reference if used
    if (bitmask::any(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::StencilRef))
    {
        vkCmdSetStencilReference(_currentCmdBuffer, VK_STENCIL_FRONT_AND_BACK, _stencilReferenceValue);
        bitmask::clear(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::StencilRef);
    }

    if (_driver->isExtendedDynamicStateSupported())
    {
        // CullMode and FrontFace via EXT dynamic state if available
        if (bitmask::any(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::CullMode))
        {
            vkCmdSetCullModeEXT(_currentCmdBuffer, _extendedDynamicState.cullMode);
            bitmask::clear(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::CullMode);
        }
        if (bitmask::any(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::FrontFace))
        {
            vkCmdSetFrontFaceEXT(_currentCmdBuffer, _extendedDynamicState.frontFace);
            bitmask::clear(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::FrontFace);
        }

        if (bitmask::any(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::PrimitiveTopology))
        {
            vkCmdSetPrimitiveTopologyEXT(_currentCmdBuffer, _extendedDynamicState.primitiveTopology);
            bitmask::clear(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::PrimitiveTopology);
        }
    }
}

void RenderContextImpl::removeCachedPipelineObjects(VkRenderPass key)
{
    if (_renderPipeline)
        _renderPipeline->removeCachedObjects(key);
}

void RenderContextImpl::removeCachedPipelineObjects(Program* key)
{
    if (_renderPipeline)
        _renderPipeline->removeCachedObjects(key);
}

void RenderContextImpl::noteGpuDraw(std::size_t count)
{
    if (!odgpudraws::s_pool) return;
    auto& sl = odgpudraws::s_slots[_frameIndex];
    if (sl.keys.size() + 2 >= odgpudraws::K) return;
    auto* prog = _programState ? _programState->getProgram() : nullptr;
    uint32_t b = 0;
    while ((1ull << b) < count) b++;
    sl.keys.push_back({prog ? prog->getProgramType() : 0u, prog ? prog->getProgramId() : 0ull, b});
    vkCmdWriteTimestamp(_currentCmdBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, odgpudraws::s_pool,
                        _frameIndex * odgpudraws::K + (uint32_t)sl.keys.size());
}

void RenderContextImpl::prepareDrawing()
{
    AXASSERT(_programState, "ProgramState must be set before drawing");
    AXASSERT(_renderPipeline, "RenderPipelineImpl must be set before drawing");
    AXASSERT(_boundPipeline, "boundPipeline must be set before drawing");

    applyPendingDynamicStates();

    // Populate CPU-side uniforms via callbacks (OpenDash: empty() first - iterating MSVC's unordered_map reads its list head,
    // a separate allocation: a cache miss per draw, ~2.7% of a ~950-draw frame in Peaceful, for a map nothing ever fills)
    if (const auto& cbs = _programState->getCallbackUniforms(); !cbs.empty())
        for (auto& cb : cbs)
            cb.second(_programState, cb.first);

    auto layoutState = _renderPipeline->getPipelineLayoutState();

    // the uniform blocks into this frame's ring; their slices' offsets are the bind's dynamic offsets (binding order)
    auto& cpuBuffer   = _programState->getUniformBuffer();
    const auto& ubos  = _programState->getActiveUniformBlockInfos();
    const bool hasUbo = !cpuBuffer.empty();
    struct DynUbo
    {
        uint32_t binding, offset, size;
        VkBuffer buf;
    };
    DynUbo dyn[8];
    uint32_t dynCount = 0;
    const VkBuffer ringBuf = _uniformRings[_frameIndex].buffer;
    for (auto& uboInfo : ubos)
    {
        if (dynCount == 8)
            break;
        uint32_t off = 0;
        VkBuffer buf = ringBuf;
        if (hasUbo)
        {
            const uint32_t used = _programState->odUsed();
            uint32_t copy       = used && used < uboInfo.sizeBytes ? used : uboInfo.sizeBytes;
            // (debug, perf only - wrong uniforms: AX_VK_DBG_UBOCOPY_MAX=<bytes> caps the copy into the ring)
            static const uint32_t dbgMax = [] { const char* e = std::getenv("AX_VK_DBG_UBOCOPY_MAX"); return e ? (uint32_t)std::atoi(e) : 0u; }();
            if (dbgMax && copy > dbgMax)
                copy = dbgMax;
            bool placed = false;
            // (OpenDash uniform arena: the program state's cached block - bound where it already is, or uploaded once there)
            ProgramState* ps = _programState;
            if (ps->odCachedBlock == static_cast<int>(uboInfo.cpuOffset) && odArenaReady())
            {
                if (ps->odArenaPos != ~0ull && ps->odArenaVer == ps->odCacheVer && ps->odArenaBytes >= copy &&
                    _odArenaHead - ps->odArenaPos < kOdArenaSafety)
                {
                    off    = static_cast<uint32_t>(ps->odArenaPos % kOdArenaSize);
                    buf    = _odArenaBuf;
                    placed = true;
                }
                else
                {
                    const uint64_t a    = _uniformRings[_frameIndex].align;
                    const uint64_t span = (std::max<uint64_t>(copy, uboInfo.sizeBytes) + a - 1) & ~(a - 1);
                    uint64_t head       = (_odArenaHead + a - 1) & ~(a - 1);
                    if (head % kOdArenaSize + span > kOdArenaSize)
                        head += kOdArenaSize - head % kOdArenaSize;   // (a slice never wraps)
                    uint64_t oldest = _odArenaFrameStart[0];
                    for (uint64_t f : _odArenaFrameStart)
                        oldest = std::min(oldest, f);
                    if (head + span <= oldest + kOdArenaSafety)
                    {
                        std::memcpy(_odArenaMap + head % kOdArenaSize, cpuBuffer.data() + uboInfo.cpuOffset, copy);
                        _odArenaHead     = head + span;
                        ps->odArenaPos   = head;
                        ps->odArenaVer   = ps->odCacheVer;
                        ps->odArenaBytes = copy;
                        off              = static_cast<uint32_t>(head % kOdArenaSize);
                        buf              = _odArenaBuf;
                        placed           = true;
                    }
                }
            }
            if (!placed)
            {
                UniformSlice sl = allocateUniformSlice(copy, uboInfo.sizeBytes);
                std::memcpy(sl.cpuPtr, cpuBuffer.data() + uboInfo.cpuOffset, copy);
                off = static_cast<uint32_t>(sl.offset);
            }
        }
        dyn[dynCount++] = {static_cast<uint32_t>(uboInfo.binding), off, static_cast<uint32_t>(uboInfo.sizeBytes), buf};
    }
    std::sort(dyn, dyn + dynCount, [](const DynUbo& x, const DynUbo& y) { return x.binding < y.binding; });
    uint32_t dynOffsets[8];
    uint64_t arenaMask = 0;   // (which bindings the arena backs: the descriptor set names its buffer)
    for (uint32_t i = 0; i < dynCount; i++)
        if (dyn[i].buf != ringBuf)
            arenaMask |= 1ull << i;

    // OpenDash: the written descriptor sets are cached per (uniform ring, textures + samplers) - see DescCacheKey.
    // AX_VK_NODESCCACHE=1: one freshly written state per draw (the old path, dynamic offsets 0)
    static const bool noCache = std::getenv("AX_VK_NODESCCACHE") != nullptr;
    DescCacheKey key;
    bool cacheable = !noCache && ubos.size() <= 8;
    if (cacheable)
    {
        key.v[key.n++] = reinterpret_cast<uint64_t>(_uniformRings[_frameIndex].buffer) ^ (hasUbo ? 0ull : 1ull);
        if (arenaMask)
        {
            key.v[key.n++] = arenaMask;
            key.v[key.n++] = reinterpret_cast<uint64_t>(_odArenaBuf);
        }
        for (const auto& [bindingIndex, bindingSet] : _programState->getTextureBindingSets())
        {
            const auto& texs = bindingSet.texs;
            if (texs.empty())
                continue;
            if (key.n + 1 + 2 * texs.size() > 18)
            {
                cacheable = false;
                break;
            }
            key.v[key.n++] = (uint64_t)(uint32_t)bindingIndex | ((uint64_t)texs.size() << 32);
            for (auto tex : texs)
            {
                auto textureImpl = static_cast<TextureImpl*>(tex);
                key.v[key.n++]   = reinterpret_cast<uint64_t>(textureImpl->internalHandle().view);
                key.v[key.n++]   = reinterpret_cast<uint64_t>(textureImpl->getSampler());
            }
        }
    }
    for (const auto& [bindingIndex, bindingSet] : _programState->getTextureBindingSets())
        for (auto tex : bindingSet.texs)
            static_cast<TextureImpl*>(tex)->setLastFenceValue(_frameFenceValue);

    DescriptorState* descriptorState = nullptr;
    bool write                       = true;
    if (cacheable)
    {
        // (an image view or a ring was destroyed since: every cached state of the layout is dropped - recycled once the
        // frames that may still bind them are done, like any per-draw state)
        const uint64_t epoch = g_axDescEpoch.load(std::memory_order_relaxed);
        if (layoutState->descCacheEpoch != epoch)
        {
            for (auto& [k, ds] : layoutState->descCache)
                _inFlightDescriptorStates[_frameIndex].emplace_back(ds);
            layoutState->descCache.clear();
            layoutState->descCacheEpoch = epoch;
        }
        auto it = layoutState->descCache.find(key);
        if (it != layoutState->descCache.end())
        {
            descriptorState = it->second;
            write           = false;
        }
        else
        {
            descriptorState = _renderPipeline->acquireDescriptorState();
            layoutState->descCache.emplace(key, descriptorState);
        }
        for (uint32_t i = 0; i < dynCount; i++)
            dynOffsets[i] = dyn[i].offset;
    }
    else
    {
        descriptorState = _renderPipeline->acquireDescriptorState();
        _inFlightDescriptorStates[_frameIndex].emplace_back(descriptorState);
        for (uint32_t i = 0; i < dynCount; i++)
            dynOffsets[i] = 0;
    }
    auto& descriptorSets = descriptorState->sets;
    assert(descriptorSets[SET_INDEX_UBO]);

    if (write)
    {
        auto& writes = _descriptorWritesPerFrame;
        writes.clear();
        writes.reserve(descriptorState->uniformDescriptorCount + descriptorState->samplerDescriptorCount + 8);
        VkDescriptorBufferInfo bufferInfos[8];   // (stable addresses for the writes' pBufferInfo)
        if (hasUbo)
            for (uint32_t i = 0; i < dynCount; i++)
            {
                VkWriteDescriptorSet& w            = writes.emplace_back();
                VkDescriptorBufferInfo& bufferInfo = bufferInfos[i];
                bufferInfo.buffer                  = dyn[i].buf;
                bufferInfo.offset                  = cacheable ? 0 : static_cast<VkDeviceSize>(dyn[i].offset);
                bufferInfo.range                   = static_cast<VkDeviceSize>(dyn[i].size);
                w.sType                            = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w.dstSet                           = descriptorSets[SET_INDEX_UBO];
                w.dstBinding                       = dyn[i].binding;
                w.descriptorType                   = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
                w.descriptorCount                  = 1;
                w.pBufferInfo                      = &bufferInfo;
            }

        // --- Samplers (set=1, binding=N) ---
        auto& imageInfos = _descriptorImageInfosPerFrame;
        imageInfos.clear();
        imageInfos.reserve(descriptorState->samplerDescriptorCount + 8);
        for (const auto& [bindingIndex, bindingSet] : _programState->getTextureBindingSets())
        {
            const auto& texs = bindingSet.texs;
            if (texs.empty())
                continue;
            const size_t offset = imageInfos.size();
            for (auto tex : texs)
            {
                auto textureImpl      = static_cast<TextureImpl*>(tex);
                auto& imageInfo       = imageInfos.emplace_back();
                imageInfo.sampler     = textureImpl->getSampler();
                imageInfo.imageView   = textureImpl->internalHandle().view;
                imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }
            VkWriteDescriptorSet& w = writes.emplace_back();
            w.sType                 = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet                = descriptorSets[SET_INDEX_SAMPLER];
            w.dstBinding            = bindingIndex;
            w.descriptorType        = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.descriptorCount       = static_cast<uint32_t>(texs.size());
            w.pImageInfo            = imageInfos.data() + offset;
        }
        if (!writes.empty())
            vkUpdateDescriptorSets(_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }

    // Bind descriptor sets: bind only the sets that exist (one dynamic offset per UBO binding of the layout)
    vkCmdBindDescriptorSets(_currentCmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, layoutState->layout, 0,
                            layoutState->descriptorSetLayoutCount, descriptorSets.data(), dynCount, dynOffsets);

    // Bind vertex buffers (OpenDash: not again while the same buffer is bound in this command buffer)
    _vertexBuffer->setLastFenceValue(_frameFenceValue);
    if (!_instanceBuffer)
    {
        VkBuffer vb = _vertexBuffer->internalHandle();
        if (vb != _boundVB || _boundInstanced)
        {
            VkBuffer buffers[]     = {vb};
            VkDeviceSize offsets[] = {0};
            vkCmdBindVertexBuffers(_currentCmdBuffer, 0, 1, buffers, offsets);
            _boundVB        = vb;
            _boundInstanced = false;
        }
    }
    else
    {
        _instanceBuffer->setLastFenceValue(_frameFenceValue);
        VkBuffer buffers[]     = {_vertexBuffer->internalHandle(), _instanceBuffer->internalHandle()};
        VkDeviceSize offsets[] = {0, 0};
        vkCmdBindVertexBuffers(_currentCmdBuffer, 0, 2, buffers, offsets);
        _boundVB        = VK_NULL_HANDLE;
        _boundInstanced = true;
    }
}

void RenderContextImpl::drawArrays(std::size_t start, std::size_t count, bool /*wireframe*/)
{
    prepareDrawing();
    vkCmdDraw(_currentCmdBuffer, static_cast<uint32_t>(count), 1, static_cast<uint32_t>(start), 0);
    noteGpuDraw(count);
}

void RenderContextImpl::drawArraysInstanced(std::size_t start, std::size_t count, int instanceCount, bool /*wireframe*/)
{
    prepareDrawing();
    vkCmdDraw(_currentCmdBuffer, static_cast<uint32_t>(count), static_cast<uint32_t>(instanceCount),
              static_cast<uint32_t>(start), 0);
}

void RenderContextImpl::drawElements(IndexFormat indexType, std::size_t count, std::size_t offset, bool /*wireframe*/)
{
    prepareDrawing();

    AXASSERT(_indexBuffer, "Index buffer must be set for drawElements");
    _indexBuffer->setLastFenceValue(_frameFenceValue);
    VkIndexType vkIndexType = toVkIndexType(indexType);
    if (_indexBuffer->internalHandle() != _boundIB || vkIndexType != _boundIBType)
    {
        vkCmdBindIndexBuffer(_currentCmdBuffer, _indexBuffer->internalHandle(), 0, vkIndexType);
        _boundIB     = _indexBuffer->internalHandle();
        _boundIBType = vkIndexType;
    }
    vkCmdDrawIndexed(_currentCmdBuffer, static_cast<uint32_t>(count), 1,
                     static_cast<uint32_t>(offset / (indexType == IndexFormat::U_SHORT ? 2u : 4u)), 0, 0);
    noteGpuDraw(count);
}

void RenderContextImpl::drawElementsInstanced(IndexFormat indexType,
                                              std::size_t count,
                                              std::size_t offset,
                                              int instanceCount,
                                              bool /*wireframe*/)
{
    prepareDrawing();

    AXASSERT(_indexBuffer, "Index buffer must be set for drawElementsInstanced");
    _indexBuffer->setLastFenceValue(_frameFenceValue);
    VkIndexType vkIndexType = toVkIndexType(indexType);
    vkCmdBindIndexBuffer(_currentCmdBuffer, _indexBuffer->internalHandle(), 0, vkIndexType);
    _boundIB     = _indexBuffer->internalHandle();
    _boundIBType = vkIndexType;
    vkCmdDrawIndexed(_currentCmdBuffer, static_cast<uint32_t>(count), static_cast<uint32_t>(instanceCount),
                     static_cast<uint32_t>(offset / (indexType == IndexFormat::U_SHORT ? 2u : 4u)), 0, 0);
}

void RenderContextImpl::readPixels(RenderTarget* rt,
                                   bool preserveAxisHint,
                                   std::function<void(const PixelBufferDesc&)> callback)
{
    if (!rt)
    {
        callback({});
        return;
    }
    rt->retain();

    _postFrameOps.emplace_back([this, rt, preserveAxisHint, callback = std::move(callback)]() mutable {
        doReadPixels(rt, preserveAxisHint, callback);
        rt->release();
    });
}

void RenderContextImpl::doReadPixels(RenderTarget* rt,
                                     bool /*preserveAxisHint*/,
                                     std::function<void(const PixelBufferDesc&)>& callback)
{
    PixelBufferDesc pbd{};
    auto* rtImpl = static_cast<RenderTargetImpl*>(rt);

    const bool isDefaultRT = rtImpl->isDefaultRenderTarget();
    const auto imageIndex  = isDefaultRT ? (_offscreen ? static_cast<uint32_t>(_frameIndex) : _imageIndex) : 0;
    auto colorAttachment   = rtImpl->getColorAttachment(imageIndex);
    if (!colorAttachment)
    {
        callback(pbd);
        return;
    }

    auto& colorDesc = colorAttachment->getDesc();

    const uint32_t width  = colorDesc.width;
    const uint32_t height = colorDesc.height;
    const VkFormat format = UtilsVK::toVKFormat(colorDesc.pixelFormat);

    // Basic stride for RGBA8
    const uint32_t pixelStride    = 4;
    const VkDeviceSize bufferSize = static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * pixelStride;

    // Create HOST_VISIBLE | COHERENT staging buffer using VMA
    VkBuffer stagingBuf = VK_NULL_HANDLE;
    VmaAllocation stagingAlloc;
    VmaAllocationCreateInfo allocInfo = {};
    allocInfo.usage                   = VMA_MEMORY_USAGE_CPU_ONLY;

    VkBufferCreateInfo bufInfo{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufInfo.size        = bufferSize;
    bufInfo.usage       = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    auto res = vmaCreateBuffer(_driver->getVmaAllocator(), &bufInfo, &allocInfo, &stagingBuf, &stagingAlloc, nullptr);
    VK_REQUIRE(res, "vmaCreateBuffer failed");

    auto submission = _driver->startIsolateSubmission();

    VkCommandBufferBeginInfo const binfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };

    const VkImage srcImage = colorAttachment->internalHandle().image;

    // Read the true current layout from tracker
    VkImageLayout currentLayout = colorAttachment->getCurrentLayout();
    if (rtImpl->isDefaultRenderTarget() && currentLayout == VK_IMAGE_LAYOUT_UNDEFINED)
        currentLayout = _offscreen ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    // Transition to TRANSFER_SRC_OPTIMAL using TextureImpl
    colorAttachment->transitionLayout(submission, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    // Copy image -> buffer
    VkBufferImageCopy copyRegion{};
    copyRegion.bufferOffset                    = 0;
    copyRegion.bufferRowLength                 = 0;  // tightly packed
    copyRegion.bufferImageHeight               = 0;
    copyRegion.imageSubresource.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.imageSubresource.mipLevel       = 0;
    copyRegion.imageSubresource.baseArrayLayer = 0;
    copyRegion.imageSubresource.layerCount     = 1;
    copyRegion.imageOffset                     = {0, 0, 0};
    copyRegion.imageExtent                     = {width, height, 1};

    vkCmdCopyImageToBuffer(submission, srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stagingBuf, 1, &copyRegion);

    // Restore to original layout using TextureImpl
    colorAttachment->transitionLayout(submission, currentLayout);

    // Submit and wait
    _driver->finishIsolateSubmission(submission);

    // Map and copy out
    void* mapped = nullptr;
    AXASSERT(vmaMapMemory(_driver->getVmaAllocator(), stagingAlloc, &mapped) == VK_SUCCESS, "vmaMapMemory failed");

    pbd._width  = width;
    pbd._height = height;
    pbd._data.resize(static_cast<size_t>(bufferSize));
    std::memcpy(pbd._data.data(), mapped, static_cast<size_t>(bufferSize));

    vmaUnmapMemory(_driver->getVmaAllocator(), stagingAlloc);

    // Cleanup
    vmaDestroyBuffer(_driver->getVmaAllocator(), stagingBuf, stagingAlloc);

    callback(pbd);
}

}  // namespace ax::rhi::vk

namespace ax::odvk
{
void (*g_preFrame)(const Ctx& c) = nullptr;
Ctx current() { return ax::rhi::vk::s_odvkImpl ? ax::rhi::vk::s_odvkImpl->odvkCtx() : Ctx{}; }
uint64_t completedFence() { return ax::rhi::vk::s_odvkImpl ? ax::rhi::vk::s_odvkImpl->odvkCompleted() : 0; }
void forgetState()
{
    if (ax::rhi::vk::s_odvkImpl)
        ax::rhi::vk::s_odvkImpl->odvkForget();
}
}  // namespace ax::odvk
