/****************************************************************************
Copyright (c) 2008-2010 Ricardo Quesada
Copyright (c) 2010-2013 cocos2d-x.org
Copyright (c) 2011      Zynga Inc.
Copyright (c) 2013-2016 Chukong Technologies Inc.
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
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

// axmol includes
#include <chrono>
#include "axmol/base/Director.h"
#include "axmol/base/LatencyProbe.h"

// standard includes
#include <string>

#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/platform/FileUtils.h"

#include "axmol/2d/ActionManager.h"
#include "axmol/2d/FontFNT.h"
#include "axmol/2d/FontAtlasCache.h"
#include "axmol/2d/AnimationCache.h"
#include "axmol/2d/Transition.h"
#include "axmol/2d/FontFreeType.h"
#include "axmol/2d/LabelAtlas.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/renderer/RenderState.h"
#include "axmol/scene/Camera.h"
#include "axmol/base/UserDefault.h"
#include "axmol/base/Utils.h"
#include "axmol/base/FPSImages.h"
#include "axmol/base/Scheduler.h"
#include "axmol/base/Macros.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/CustomEvent.h"
#include "axmol/base/Logging.h"
#include "axmol/base/AutoreleasePool.h"
#include "axmol/base/Environment.h"
#include "axmol/base/ObjectFactory.h"
#include "axmol/base/RefPtr.h"
#include "axmol/platform/Application.h"
#include <atomic>
#if defined(AX_ENABLE_AUDIO)
#    include "axmol/audio/AudioEngine.h"
#endif

#if AX_ENABLE_SCRIPT_BINDING
#    include "axmol/base/ScriptSupport.h"
#endif

#include "axmol/rhi/SamplerCache.h"
#include "axmol/rhi/DriverContext.h"
#include "axmol/renderer/VertexLayoutManager.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#ifdef _WIN32
#    define OD_SPIN_PAUSE() YieldProcessor()   // (Windows.h: platform/win32/StdC-win32.h)
#elif defined(__x86_64__) || defined(__i386__)
#    include <immintrin.h>
#    define OD_SPIN_PAUSE() _mm_pause()
#else
#    define OD_SPIN_PAUSE() ((void)0)
#endif

#if defined(AX_ENABLE_3D)
#    include "axmol/3d/VertexInputBinding.h"
#    include "axmol/3d/MeshDataCache.h"
#endif

namespace ax
{
#define kDefaultFPS 60  // 60 frames per second

void (*Director::s_odWillSwitchToScene)(Scene*) = nullptr;

std::string_view Director::EVENT_BEFORE_SET_NEXT_SCENE = "director_before_set_next_scene"sv;
std::string_view Director::EVENT_AFTER_SET_NEXT_SCENE  = "director_after_set_next_scene"sv;
std::string_view Director::EVENT_PROJECTION_CHANGED    = "director_projection_changed"sv;
std::string_view Director::EVENT_AFTER_DRAW            = "director_after_draw"sv;
std::string_view Director::EVENT_AFTER_VISIT           = "director_after_visit"sv;
std::string_view Director::EVENT_BEFORE_UPDATE         = "director_before_update"sv;
std::string_view Director::EVENT_AFTER_UPDATE          = "director_after_update"sv;
std::string_view Director::EVENT_BEFORE_DRAW           = "director_before_draw"sv;
std::string_view Director::EVENT_RESET                 = "director_reset"sv;
std::string_view Director::EVENT_DISPOSING             = "director_disposing"sv;
std::string_view Director::EVENT_BEFORE_GFX_DROP       = "director_before_gfx_drop"sv;
std::string_view Director::EVENT_AFTER_GFX_DROP        = "director_after_gfx_drop"sv;

// clang-format off
static constexpr std::string_view kWindowPlatformNameMap[] = {
    "Unknown"sv,
    "Win32"sv,
    "CoreWindow"sv,
    "Cocoa"sv,
    "X11"sv,
    "Wayland"sv,
    "UIKit"sv,
    "Android"sv,
    "Web"sv,
};
// clang-format on

Director* Director::s_SharedDirector = nullptr;

Director* Director::getInstance()
{
    if (!s_SharedDirector)
    {
        s_SharedDirector = new Director();
        AXASSERT(s_SharedDirector, "FATAL: Not enough memory");
        s_SharedDirector->init();
    }

    return s_SharedDirector;
}

void Director::destroyInstance()
{
    if (s_SharedDirector)
    {
        s_SharedDirector->dispatchDisposing();
        AX_SAFE_DELETE(s_SharedDirector);
    }
}

Director::Director() {}

bool Director::init()
{
    odrt::setMainThread();
    setDefaultValues();

    _scenesStack.reserve(15);

    // FPS
    _lastUpdate = std::chrono::steady_clock::now();

    auto concurrency = Environment::getInstance()->getValue("axmol.concurrency", Value{-1}).asInt();
    _jobSystem       = new JobSystem(concurrency);

#ifdef AX_ENABLE_CONSOLE
    _console = new Console();
#endif
    // scheduler
    _scheduler = new Scheduler();
    // action manager
    _actionManager = new ActionManager();
    _scheduler->scheduleUpdate(_actionManager, Scheduler::PRIORITY_SYSTEM, false);

    _eventDispatcher = new EventDispatcher();

    _beforeSetNextScene = new CustomEvent(EVENT_BEFORE_SET_NEXT_SCENE);
    _beforeSetNextScene->setUserData(this);
    _afterSetNextScene = new CustomEvent(EVENT_AFTER_SET_NEXT_SCENE);
    _afterSetNextScene->setUserData(this);
    _eventAfterDraw = new CustomEvent(EVENT_AFTER_DRAW);
    _eventAfterDraw->setUserData(this);
    _eventBeforeDraw = new CustomEvent(EVENT_BEFORE_DRAW);
    _eventBeforeDraw->setUserData(this);
    _eventAfterVisit = new CustomEvent(EVENT_AFTER_VISIT);
    _eventAfterVisit->setUserData(this);
    _eventBeforeUpdate = new CustomEvent(EVENT_BEFORE_UPDATE);
    _eventBeforeUpdate->setUserData(this);
    _eventAfterUpdate = new CustomEvent(EVENT_AFTER_UPDATE);
    _eventAfterUpdate->setUserData(this);
    _eventProjectionChanged = new CustomEvent(EVENT_PROJECTION_CHANGED);
    _eventProjectionChanged->setUserData(this);

    _eventDirectorReset = new CustomEvent(EVENT_RESET);
    _eventDirectorReset->setUserData(this);
    _eventDirectorDisposing = new CustomEvent(EVENT_DISPOSING);
    _eventDirectorDisposing->setUserData(this);

    _eventBeforeGfxDrop = new CustomEvent(EVENT_BEFORE_GFX_DROP);
    _eventBeforeGfxDrop->setUserData(this);
    _eventAfterGfxDrop = new CustomEvent(EVENT_AFTER_GFX_DROP);
    _eventAfterGfxDrop->setUserData(this);

    // init TextureCache
    initTextureCache();
    initMatrixStack();

    _renderer = new Renderer;

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    // listen the event that renderer was recreated on Android/WP8
    _rendererRecreatedListener = CustomEventListener::create(EVENT_RENDERER_RECREATED, [this](CustomEvent*) {
        _isStatusLabelUpdated = true;  // Force recreation of textures
        rhi::SamplerCache::getInstance()->rebuild();
        rhi::ShaderCache::getInstance()->recompileAll();
    });

    _eventDispatcher->addEventListenerWithFixedPriority(_rendererRecreatedListener, -2);
#endif

    return true;
}

Director::~Director()
{
    if (_renderer)
        odJoinRenderJob();
    AXLOGD("deallocing Director: {}", fmt::ptr(this));

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    _eventDispatcher->removeEventListener(_rendererRecreatedListener);
    _rendererRecreatedListener = nullptr;
#endif

    AX_SAFE_RELEASE(_scheduler);

    AX_SAFE_RELEASE(_actionManager);

    AX_SAFE_RELEASE(_beforeSetNextScene);
    AX_SAFE_RELEASE(_afterSetNextScene);
    AX_SAFE_RELEASE(_eventBeforeUpdate);
    AX_SAFE_RELEASE(_eventAfterUpdate);
    AX_SAFE_RELEASE(_eventAfterDraw);
    AX_SAFE_RELEASE(_eventBeforeDraw);
    AX_SAFE_RELEASE(_eventAfterVisit);
    AX_SAFE_RELEASE(_eventProjectionChanged);
    AX_SAFE_RELEASE(_eventDirectorReset);
    AX_SAFE_RELEASE(_eventDirectorDisposing);
    AX_SAFE_RELEASE(_eventBeforeGfxDrop);
    AX_SAFE_RELEASE(_eventAfterGfxDrop);
#ifdef AX_ENABLE_CONSOLE
    delete _console;
#endif

    _eventDispatcher->removeAllEventListeners();
    AX_SAFE_RELEASE(_eventDispatcher);

    Environment::destroyInstance();
    ObjectFactory::destroyInstance();
    QuadCommand::destroyIsolatedIndices();

#if AX_ENABLE_SCRIPT_BINDING
    // !!!All ax::Object instances depends on ScriptEngineManager when script bind enabled
    ScriptEngineManager::destroyInstance();
#endif

    AX_SAFE_DELETE(_jobSystem);

    /** clean auto release pool. */
    PoolManager::destroyInstance();

    s_SharedDirector = nullptr;
}

void Director::dispatchDisposing()
{
    _eventDispatcher->dispatchEvent(_eventDirectorDisposing);
}

void Director::setDefaultValues()
{
    auto env = Environment::getInstance();

    // default FPS
    float fps             = env->getValue("axmol.fps", Value(kDefaultFPS)).asFloat();
    _oldAnimationInterval = _animationInterval = 1.0f / fps;

    // Display FPS
    _statsDisplay = env->getValue("axmol.display_fps", Value(false)).asBool();

    // GL projection
    std::string projection = env->getValue("axmol.gl.projection", Value("3d")).asString();
    if (projection == "3d")
        _projection = Projection::_3D;
    else if (projection == "2d")
        _projection = Projection::_2D;
    else if (projection == "custom")
        _projection = Projection::CUSTOM;
    else
        AXASSERT(false, "Invalid projection value");

    /* !!!Notes
    ** All compressed image should do PMA at texture convert tools(such as astcenc-2.2+ with -pp-premultiply)
    ** or GPU fragment shader
    */

    // PVR v2 has alpha premultiplied ?
    bool pvr_alpha_premultiplied = env->getValue("axmol.texture.pvrv2_has_alpha_premultiplied", Value(false)).asBool();
    Image::setCompressedImagesHavePMA(Image::CompressedImagePMAFlag::PVR, pvr_alpha_premultiplied);

    // ASTC has alpha premultiplied ?
    bool astc_alpha_premultiplied = env->getValue("axmol.texture.astc_has_pma", Value{true}).asBool();
    Image::setCompressedImagesHavePMA(Image::CompressedImagePMAFlag::ASTC, astc_alpha_premultiplied);

    // ETC2 has alpha premultiplied ?
    // Note: no suitable tools(etc2comp, Mali Texture Compression Tool, PVRTexTool) support do PMA currently, so set
    // etc2 PMA default to `false`
    bool etc2_alpha_premultiplied = env->getValue("axmol.texture.etc2_has_pma", Value{false}).asBool();
    Image::setCompressedImagesHavePMA(Image::CompressedImagePMAFlag::ETC2, etc2_alpha_premultiplied);
}

void Director::setRenderDefaults()
{
    // This method SHOULD be called only after _renderView was initialized
    AXASSERT(_renderView, "render view should not be null");

    _renderer->setDepthTest(false);
    _renderer->setDepthCompareFunc(rhi::CompareFunc::LESS_EQUAL);
    setProjection(_projection);
}

// Draw the Scene
extern int g_axFrameRepeat;           // OpenDash capture fast-forward (defined below)
extern bool (*g_axFrameRepeatStop)();

// OpenDash: per-phase CPU time of drawScene (OPENDASH_PERFLOG reads it): 0 begin frame, 1 visit, 2 renderer, 3 end frame
double g_axPhaseMs[4] = {};
std::atomic<uint64_t> g_axRenderThreadNative{0};
std::atomic<uint64_t> g_axPresentThreadNative{0};   // (Linux: the Vulkan present worker's)   // (Linux: the render thread's pthread_t, for the sampling profiler)
bool g_axPhaseTiming = false;
namespace
{
struct PhaseMs
{
    int i;
    std::chrono::steady_clock::time_point t0;
    explicit PhaseMs(int k) : i(g_axPhaseTiming ? k : -1) { if (i >= 0) t0 = std::chrono::steady_clock::now(); }
    ~PhaseMs() { if (i >= 0) g_axPhaseMs[i] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
};
}  // namespace
// (the rest of mainLoop's time: 0 event polling, 1 the scheduler update (every scheduled update, the game's included), 2 the
// scene tick, 3 presentFrame - OPENDASH_PERFLOG's per-frame split)
double g_axPhaseMs2[4] = {};
// OpenDash probe OPENDASH_FRAMETL=<file>: per drawn frame, the physics tick (g_axOdTickProbe, set by the game)
// and phase ms; written at exit.
int (*g_axOdTickProbe)() = nullptr;
float g_axOdSlot[40] = {};   // (the game's own phase timers for the frame, ms - OPENDASH_FRAMETL columns s0..s15; s16..s23 counters)
bool g_axOdSlotOn = std::getenv("OPENDASH_FRAMETL") != nullptr;
namespace odtl
{
struct Row { uint32_t frame; int tick; float pre, upd, join, begin, visit, rest; float slot[40]; };
static std::vector<Row> s_rows;
static const char* path() { static const char* p = std::getenv("OPENDASH_FRAMETL"); return p; }
static void dump()
{
    if (!path() || s_rows.empty()) return;
    if (FILE* f = std::fopen(path(), "w"))
    {
        std::fprintf(f, "frame,tick,pre,upd,join,begin,visit,rest");
        for (int i = 0; i < 40; i++) std::fprintf(f, ",s%d", i);
        std::fprintf(f, "\n");
        for (const Row& r : s_rows)
        {
            std::fprintf(f, "%u,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f", r.frame, r.tick, r.pre, r.upd, r.join, r.begin, r.visit, r.rest);
            for (int i = 0; i < 40; i++) std::fprintf(f, ",%.4f", r.slot[i]);
            std::fprintf(f, "\n");
        }
        std::fclose(f);
    }
}
struct Frame
{
    using clk = std::chrono::steady_clock;
    bool on = path() != nullptr, done = false;
    clk::time_point t0 = on ? clk::now() : clk::time_point{}, tu0{}, tu1{}, tj{}, tb{}, tv{};
    uint32_t frame = 0;
    static float ms(clk::time_point a, clk::time_point b) { return std::chrono::duration<float, std::milli>(b - a).count(); }
    void mark(clk::time_point& t) { if (on) t = clk::now(); }
    ~Frame()
    {
        if (!on || !done) return;
        static bool reg = (std::atexit(dump), true);
        (void)reg;
        if (s_rows.capacity() == 0) s_rows.reserve(1 << 20);
        const auto te = clk::now();
        Row r{frame, g_axOdTickProbe ? g_axOdTickProbe() : -1, ms(t0, tu0), ms(tu0, tu1), ms(tu1, tj), ms(tj, tb), ms(tb, tv), ms(tv, te), {}};
        for (int i = 0; i < 40; i++) { r.slot[i] = g_axOdSlot[i]; g_axOdSlot[i] = 0.f; }
        s_rows.push_back(r);
    }
};
}  // namespace odtl
void odFrameTlDump() { odtl::dump(); }
namespace
{
struct PhaseMs2
{
    int i;
    std::chrono::steady_clock::time_point t0;
    explicit PhaseMs2(int k) : i(g_axPhaseTiming ? k : -1) { if (i >= 0) t0 = std::chrono::steady_clock::now(); }
    ~PhaseMs2() { if (i >= 0) g_axPhaseMs2[i] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
};
}  // namespace

// OpenDash: the render backend knows when a frame reaches the screen (Vulkan present wait) - the platform loop then
// needs no vblank wait of its own (Application-win32.cpp)
bool g_axFrameLatencyFeedback = false;
// OpenDash: the platform's own time (steady clock, s) of the pointer event being dispatched right now, 0 = unknown -
// Click Between Steps places the press by it (Android: MotionEvent.getEventTime; GameToolbox::takeInputTimestamp)
double g_axPointerEventTime = 0.0;
// OpenDash: the game asks the platform loop (Application-win32.cpp vblank pacing) to let the display queue run empty
// at a moment that hides it (PlayLayer: the start delay, a death).
bool g_axLatencyDrainRequest = false;
double g_axGpuFrameSec = 0.0;   // OpenDash: the GPU time of a recent frame (Vulkan timestamps when there is no present wait)

// OpenDash: Draw Divide (option 9005): the loop runs at the frame-rate target and draws once per refresh. The platform loop
// sets g_axDrawDivideActive and g_axFrameWillDraw (this loop draws), before renderFrame.
bool g_axDrawDivide       = false;
bool g_axDrawDivideActive = false;
bool g_axFrameWillDraw    = true;
// OpenDash: loops and summed delta since the last drawn frame (this one included), for the FPS label: with Draw Divide
// it shows the loop rate (GD's showFPSLabel counts drawn frames only; identical when every loop draws).
unsigned g_axLoopsSinceDraw = 0;
float g_axLoopDtSinceDraw   = 0.f;
// OpenDash Draw Divide: may this undrawn loop skip its update too? The game answers (PlayLayer::loopSkippable: no 1/240 s
// step due); skipped deltas are summed into the next update, never more than 0.05 s. Null = every loop updates.
bool (*g_axLoopSkippable)(float) = nullptr;
static double s_axSkippedDt      = 0.0;
// (this loop's delta before calculateDeltaTime's 1 us floor: a skipped loop is shorter than that, and the floor made the
// summed time run ahead of the clock - the menu 5x too fast at 5 M loops/s)
static double s_axRawDt          = 0.0;
// g_axLoopIdle: the game sets it with a true answer on a menu at rest; skipped loops there poll input at most every 0.1 ms
// (g_axLoopIdleSkipped = the last loop was one; the Win32 loop's own poll after renderFrame reads it).
bool g_axLoopIdle        = false;
bool g_axLoopIdleSkipped = false;
// g_axLoopSkipped = the last loop skipped its update (menu or level); g_axLoopIdleSec = with a true answer, the game's
// director time until its next step is due, counted from that loop (the Win32 loop spends it in its inner loop)
bool g_axLoopSkipped     = false;
double g_axLoopIdleSec   = 0.0;
unsigned g_axRateLoops   = 0;   // (OPENDASH_LOOPRATE: the loops of the second so far; the Win32 loop adds its idle ones)
// OpenDash: the steady-clock time (s) the last present call returned (any thread; RenderContextVK presentDone)
std::atomic<double> g_axPresentDoneSec{0.0};
// OpenDash: the steady-clock time (s) the last present-wait id was seen on screen, and how many have been (the
// present-wait thread, RenderContextVK presentWaitLoop): the Linux loop's vblank clock
std::atomic<double> g_axDisplayedSec{0.0};
std::atomic<uint64_t> g_axDisplayedCount{0};

bool presentVsyncWanted()
{
    return Application::getContextAttrs().vsync || g_axDrawDivideActive;
}

void Director::waitFrameLatency()
{
    if (_latencyWaited)
        return;
    _latencyWaited = true;
    latprobe::g_frame.fetch_add(1, std::memory_order_relaxed);
    const uint64_t f = latprobe::g_frame.load(std::memory_order_relaxed);
    if (latprobe::on())
        latprobe::record('F', f, latprobe::now());
    if (_renderer)
        _renderer->waitFrameLatency();
    if (latprobe::on())
        latprobe::record('W', f, latprobe::now());
}

bool Director::pollFrameLatency()
{
    if (_latencyWaited)
        return true;
    if (_renderer && !_renderer->pollFrameLatency())
        return false;
    _latencyWaited = true;
    latprobe::g_frame.fetch_add(1, std::memory_order_relaxed);
    if (latprobe::on())
    {
        const uint64_t f = latprobe::g_frame.load(std::memory_order_relaxed);
        const double t   = latprobe::now();
        latprobe::record('F', f, t);
        latprobe::record('W', f, t);
    }
    return true;
}

// ---- OpenDash render thread (AX_RENDER_THREAD=1, Vulkan): frame N's commands are detached batches
// (Renderer::odDetachBatch) run by the render thread while main updates N+1; it joins before touching the renderer.
extern double g_axRenderQueueMs;   // (Scene.cpp)
namespace
{
struct OdRenderThread
{
    std::mutex m;
    std::condition_variable cv;
    std::function<void()> job;
    bool has = false;
    std::atomic<bool> done{true};
    bool started = false;
    void start()
    {
        started = true;
        std::thread([this] {
            odrt::setRenderThread(true);
#if defined(__linux__) && !defined(__ANDROID__)
            g_axRenderThreadNative = (uint64_t)pthread_self();   // (OpenDash's sampling profiler: OPENDASH_PROFILE_RT=1)
#endif
#ifdef _WIN32
            // (a P-core: the job is on the frame's critical path when the update is shorter - AX_RENDER_THREAD_IDEAL=<n>)
            if (const char* e = std::getenv("AX_RENDER_THREAD_MASK"))
                SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)std::strtoull(e, nullptr, 16));
            if (const char* e = std::getenv("AX_RENDER_THREAD_IDEAL"))
                SetThreadIdealProcessor(GetCurrentThread(), (DWORD)std::atoi(e));
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
            for (;;)
            {
                std::function<void()> f;
                {
                    // (spin a little first: the next job comes one frame later - ~1 ms at the frame rates this is for)
                    const auto t0 = std::chrono::steady_clock::now();
                    for (unsigned n = 0;; n++)
                    {
                        {
                            std::unique_lock<std::mutex> lk(m, std::try_to_lock);
                            if (lk.owns_lock() && has)
                                break;
                        }
                        if ((n & 255) == 255 && std::chrono::steady_clock::now() - t0 > std::chrono::microseconds(300))
                            break;
                        OD_SPIN_PAUSE();
                    }
                    std::unique_lock<std::mutex> lk(m);
                    cv.wait(lk, [this] { return has; });
                    f   = std::move(job);
                    has = false;
                }
                f();
                odrt::g_running.store(false, std::memory_order_release);
                done.store(true, std::memory_order_release);
            }
        }).detach();
    }
    void run(std::function<void()> f)
    {
        if (!started)
            start();
        done.store(false, std::memory_order_release);
        odrt::g_running.store(true, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lk(m);
            job = std::move(f);
            has = true;
        }
        cv.notify_one();
    }
    void wait()
    {
        while (!done.load(std::memory_order_acquire))
            OD_SPIN_PAUSE();
    }
};
OdRenderThread* s_odRT = nullptr;   // (never destroyed: the thread is detached)
// AX_RENDER_THREAD: 1 = adaptive (default when set), 2 = every frame. Adaptive: only while the loop is CPU-bound (drawScene
// above AX_RENDER_THREAD_MIN_MS, default 0.6, interval within 25% of it); 8 frames switch it on, 30 off (hysteresis).
int odRenderThreadMode()
{
    static const int mode = [] {
        if (!rhi::DriverContext::isVulkan())
            return 0;
        const char* e = std::getenv("AX_RENDER_THREAD");
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
        if (!e)
            return 1;   // (desktop Vulkan: adaptive by default - AX_RENDER_THREAD=0 off)
#endif
        if (!e)
            return 0;
        return e[0] == '2' ? 2 : e[0] == '1' ? 1 : 0;
    }();
    return mode;
}
struct OdRtPolicy
{
    double workEw = 0.0, intervalEw = 0.0;
    std::chrono::steady_clock::time_point lastStart{};
    bool haveLast = false, on = false;
    int streak = 0;
    // (Linux desktop: 0, any uncapped CPU-bound frame; Mesa's driver calls make the job pay off on light frames too.
    // A frame cap / vsync still keeps it off via the interval test)
#if defined(__linux__) && !defined(__ANDROID__)
    double minMs = [] { const char* e = std::getenv("AX_RENDER_THREAD_MIN_MS"); return e ? std::atof(e) : 0.0; }();
#else
    double minMs = [] { const char* e = std::getenv("AX_RENDER_THREAD_MIN_MS"); return e ? std::atof(e) : 0.6; }();
#endif
    void frameStart(std::chrono::steady_clock::time_point t)
    {
        if (haveLast)
        {
            const double iv = std::chrono::duration<double, std::milli>(t - lastStart).count();
            intervalEw      = intervalEw == 0.0 ? iv : intervalEw * 0.95 + iv * 0.05;
        }
        lastStart = t;
        haveLast  = true;
    }
    void frameEnd(double workMs)
    {
        workEw         = workEw == 0.0 ? workMs : workEw * 0.95 + workMs * 0.05;
        const bool cpu = workEw >= minMs && intervalEw <= workEw * 1.25 + 0.05;
        if (cpu != on)
        {
            if (++streak >= (cpu ? 8 : 30))
            {
                on     = cpu;
                streak = 0;
            }
        }
        else
            streak = 0;
    }
};
OdRtPolicy s_odRtPolicy;
bool odRenderThreadWanted()
{
    const int m = odRenderThreadMode();
    return m == 2 || (m == 1 && s_odRtPolicy.on);
}
}  // namespace

double g_axRtJoinWaitMs = 0.0;   // (perf log: the main thread's waits for the render thread's job)
uint64_t g_axRtJoins     = 0;
uint64_t g_axRtDeepJobs = 0, g_axRtShallowJobs = 0, g_axRtFallbacks = 0;   // (perf log)
namespace
{
// Deep mode (AX_RENDER_THREAD_DEEP): the next visit runs while the job draws; the job begins its own frame and runs its
// pre-tasks (uploads that read streams the next visit patches: the visit waits only for them, s_odPreDone).
bool s_odFrameBegun = false;
std::atomic<bool> s_odPreDone{true};
uint32_t s_odGen = 0;
bool odDeepWanted()
{
    // (opt-in: correct but slower on some GPUs: the job's own beginFrame waits on the GPU fence and the program states copy
    // the owner tables every frame)
    static const bool on = [] { const char* e = std::getenv("AX_RENDER_THREAD_DEEP"); return e && e[0] == '1'; }();
    return on;
}
void odWaitRT()
{
    if (!s_odRT || !odrt::g_running.load(std::memory_order_acquire))
        return;
    const auto t0 = std::chrono::steady_clock::now();
    s_odRT->wait();
    g_axRtJoinWaitMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
}  // namespace

void Director::odJoinRenderJob()
{
    if (!odrt::g_inFlight.load(std::memory_order_acquire))
        return;
    {
        const auto t0 = std::chrono::steady_clock::now();
        s_odRT->wait();
        g_axRtJoinWaitMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        g_axRtJoins++;
    }
    odrt::g_inFlight.store(false, std::memory_order_release);
    odrt::g_deep.store(false, std::memory_order_release);
    _renderer->odFinishJob();
    odrt::g_deferring.store(false, std::memory_order_release);
    odrt::flushDeferred();
}

void Director::odDeepFallback()
{
    // (a render() / readback in the middle of a visit a deep job overlaps: the job done and finished, the frame begun here -
    // the rest of the frame as without the render thread)
    if (!odrt::g_inFlight.load(std::memory_order_acquire) || !odrt::g_deep.load(std::memory_order_acquire) || s_odFrameBegun)
        return;
    g_axRtFallbacks++;
    odJoinRenderJob();
    _renderer->beginFrame();
    s_odFrameBegun = true;
}

void Director::drawScene()
{
    odtl::Frame odTl;
    auto odFrameT0 = std::chrono::steady_clock::now();   // (OpenDash render thread policy: this frame's main-thread work)
    struct OdFrameEnd
    {
        std::chrono::steady_clock::time_point t0;
        bool drawn = false;
        ~OdFrameEnd()
        {
            if (drawn && odRenderThreadMode() == 1)
                s_odRtPolicy.frameEnd(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        }
    } odFrameEnd{odFrameT0};
    // OpenDash: wait for the display (RenderContext::waitFrameLatency) BEFORE polling input, else input shows that much
    // later. Draw Divide: an undrawn loop waits for nothing.
    bool draw = !g_axDrawDivideActive || g_axFrameWillDraw;
    if (draw && presentVsyncWanted())
        odJoinRenderJob();   // (OpenDash render thread: the vsync latency paths read the present state the job's endFrame writes)
    if (draw)
        waitFrameLatency();
    _latencyWaited = false;
    // (the policy's work starts after the latency wait: under vsync / a latency limit that wait is idle, not work)
    odFrameT0         = std::chrono::steady_clock::now();
    odFrameEnd.t0     = odFrameT0;
    // (input the platform posted while the frame waited - Android's touches arrive as frame-boundary tasks: without
    // this they would wait for the next frame)
    performFrameBoundaryTasks();

    // calculate "global" dt
    calculateDeltaTime();
    g_axLoopsSinceDraw++;
    g_axLoopDtSinceDraw += (float)s_axRawDt;

    if (_renderView)
    {
        static std::chrono::steady_clock::time_point lastPoll;
        const auto pollNow = std::chrono::steady_clock::now();
        if (draw || !g_axLoopIdleSkipped || pollNow - lastPoll >= std::chrono::microseconds(100))
        {
            lastPoll = pollNow;
            PhaseMs2 ph2(0);
            _renderView->pollEvents();
        }
    }
    g_axLoopIdleSkipped = false;
    g_axLoopSkipped     = false;

    // OPENDASH_LOOPRATE=<file> (probe): once a second of director time, the loops, the updates and the drawn frames in it
    static FILE* rateLog = [] { const char* p = std::getenv("OPENDASH_LOOPRATE"); return p ? std::fopen(p, "w") : nullptr; }();
    static unsigned rateUpdates = 0, rateDraws = 0;
    static unsigned rateWhy[5] = {};   // (undrawn loops that updated: why the skip was not taken)
    unsigned& rateLoops = g_axRateLoops;
    static double rateTime = 0.0;
    if (rateLog)
    {
        rateLoops++;
        rateTime += s_axRawDt;
        if (rateTime >= 1.0)
        {
            std::fprintf(rateLog, "%.3f s: %u loops %u updates %u draws (not asked: paused %u scene %u queued %u 50ms %u; game no %u)\n",
                         rateTime, rateLoops, rateUpdates, rateDraws, rateWhy[0], rateWhy[1], rateWhy[2], rateWhy[3], rateWhy[4]);
            std::fflush(rateLog);
            rateLoops = rateUpdates = rateDraws = 0;
            for (unsigned& w : rateWhy)
                w = 0;
            rateTime                             = 0.0;
        }
    }

    // OpenDash Draw Divide: an undrawn loop with nothing to step (g_axLoopSkippable) ends here, its delta kept
    if (!draw && g_axLoopSkippable && !_paused && !_nextScene && !(_renderer && _renderer->hasQueuedCommands()) &&
        s_axSkippedDt + s_axRawDt < 0.05 && g_axLoopSkippable((float)(s_axSkippedDt + s_axRawDt)))
    {
        s_axSkippedDt += s_axRawDt;
        g_axLoopIdleSkipped = g_axLoopIdle;
        g_axLoopSkipped     = true;
        return;
    }
    if (rateLog && !draw && g_axLoopSkippable)
        rateWhy[_paused ? 0 : _nextScene ? 1 : (_renderer && _renderer->hasQueuedCommands()) ? 2 : s_axSkippedDt + s_axRawDt >= 0.05 ? 3 : 4]++;
    if (s_axSkippedDt > 0.0)
        _deltaTime = MAX(1e-6f, (float)(s_axSkippedDt + s_axRawDt));
    s_axSkippedDt = 0.0;
    rateUpdates++;
    rateDraws += draw;

    // tick before glClear: issue #533
    odTl.mark(odTl.tu0);
    if (!_paused)
    {
        PhaseMs2 ph2(1);
        _eventDispatcher->dispatchEvent(_eventBeforeUpdate);
        _scheduler->update(_deltaTime);
        for (int i = 1; i < g_axFrameRepeat && !_nextScene && !(g_axFrameRepeatStop && g_axFrameRepeatStop()); i++)
            _scheduler->update(_deltaTime);
        performFrameTasks(_nextUpdateTasks);
        _eventDispatcher->dispatchEvent(_eventAfterUpdate);
    }

    // OpenDash Draw Divide: an undrawn loop ends after its update (scheduler update, setNextScene), except when the update
    // queued render work (PlayerObject::playDefaultDeathEffect): its commands point at objects the autorelease pool frees.
    if (!draw && _renderer && _renderer->hasQueuedCommands())
    {
        draw              = true;
        g_axFrameWillDraw = true;
        // AX_DIVIDE_FORCELOG=<file> (probe): one line per loop drawn for its queued commands
        static FILE* forceLog = [] { const char* p = std::getenv("AX_DIVIDE_FORCELOG"); return p ? std::fopen(p, "w") : nullptr; }();
        if (forceLog)
        {
            std::fprintf(forceLog, "forced draw at loop %u\n", _totalFrames);
            std::fflush(forceLog);
        }
    }
    if (!draw)
    {
        if (_nextScene)
            setNextScene();
        if (_runningScene)
            _runningScene->tick(_deltaTime);
        return;
    }

    // OpenDash: begin the frame (fence wait + acquire) AFTER the game logic so the previous present and the GPU overlap
    // the update. With a deep render-thread job the job begins this frame itself, after its pre-tasks.
    odTl.mark(odTl.tu1);
    const bool odDeepIn = odrt::g_inFlight.load(std::memory_order_acquire) && odrt::g_deep.load(std::memory_order_acquire);
    if (!odDeepIn)
        odJoinRenderJob();
    else if (!s_odPreDone.load(std::memory_order_acquire))
    {
        const auto t0 = std::chrono::steady_clock::now();
        while (!s_odPreDone.load(std::memory_order_acquire))
            OD_SPIN_PAUSE();
        g_axRtJoinWaitMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    if (odRenderThreadMode() == 1)
    {
        s_odRtPolicy.frameStart(odFrameT0);
        odFrameEnd.drawn = true;
    }
    bool canRender = true;
    s_odFrameBegun = !odDeepIn;
    odTl.mark(odTl.tj);
    if (!odDeepIn)
    {
        PhaseMs ph(0);
        canRender = _renderer->beginFrame();
    }
    odTl.mark(odTl.tb);

    if (!canRender) [[unlikely]]
    {
        // OpenDash: no swapchain (display off / minimized) must not freeze the game on its first
        // scene - still perform a pending scene switch, just skip drawing.
        if (_nextScene)
            setNextScene();
        return;
    }

    _renderer->clear(ClearFlag::ALL, _clearColor, 1, 0, -10000.0);

    _eventDispatcher->dispatchEvent(_eventBeforeDraw);

    /* to avoid flickr, nextScene MUST be here: after tick and before draw.
     * FIXME: Which bug is this one. It seems that it can't be reproduced with v0.9
     */
    if (_nextScene)
    {
        setNextScene();
    }

    pushMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);

    // OpenDash render thread: this frame's commands go to a job - one visible camera (a later camera's apply would change
    // the viewport an earlier one's batch renders with) and no after-draw listener (it expects the frame rendered)
    bool odDefer = false;
    if (odRenderThreadWanted() && _runningScene && !_eventDispatcher->hasEventListener(EVENT_AFTER_DRAW))
    {
        int cams = 0;
        for (const auto& camera : _runningScene->getCameras())
            cams += camera->isVisible() ? 1 : 0;
        odDefer = cams == 1;
    }
    _renderer->odDeferRender = odDefer;

    if (_runningScene)
    {
        {
            PhaseMs2 ph2(2);
            _runningScene->tick(_deltaTime);
        }

        // clear draw stats
        _renderer->clearDrawStats();

        // render the scene
        PhaseMs ph(1);
        if (_renderView)
            _renderView->renderScene(_runningScene, _renderer);

        _eventDispatcher->dispatchEvent(_eventAfterVisit);
    }
    odTl.mark(odTl.tv);
    odTl.frame = _totalFrames;
    odTl.done  = true;

    // draw the notifications node
    if (_notificationNode)
    {
        _notificationNode->visit(_renderer, Mat4::identity, 0);
    }

    updateFrameRate();

    if (_statsDisplay)
    {
#if !AX_STRIP_FPS
        showStats();
#endif
    }

    if (odDefer)
        _renderer->odDetachBatch();
    else
    {
        PhaseMs ph(2);
        _renderer->render();
    }
    _renderer->odDeferRender = false;

    _eventDispatcher->dispatchEvent(_eventAfterDraw);

    popMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);

    _totalFrames++;
    g_axLoopsSinceDraw  = 0;
    g_axLoopDtSinceDraw = 0.f;

    if (odDefer)
    {
        // (the job: [begin the frame,] its pre-tasks, execute the batches, end the frame - presentFrame is GL's swap, nothing
        // on Vulkan. A deep job still drawing the previous frame: waited for and finished first, then this frame's copies.)
        if (!s_odRT)
            s_odRT = new OdRenderThread();
        if (!odrt::g_join)
            odrt::g_join = [] {
                if (odrt::g_deep.load(std::memory_order_acquire))
                    odWaitRT();   // (a deep job: waited for, finished at the hand-off)
                else
                    Director::getInstance()->odJoinRenderJob();
            };
        if (!odrt::g_deepFallback)
            odrt::g_deepFallback = [] { Director::getInstance()->odDeepFallback(); };
        if (odrt::g_inFlight.load(std::memory_order_acquire))
            odJoinRenderJob();
        const uint32_t gen = ++s_odGen;
        bool deep          = odDeepWanted() && _renderer->odPrepareDeep(gen);
        if (!deep)
            _renderer->odSnapshotTriangles();
        (deep ? g_axRtDeepJobs : g_axRtShallowJobs)++;
        _renderer->odLaunch();
        odrt::g_jobGen.store(gen, std::memory_order_relaxed);
        odrt::g_deep.store(deep, std::memory_order_release);
        odrt::g_deferring.store(true, std::memory_order_release);
        odrt::g_inFlight.store(true, std::memory_order_release);
        s_odPreDone.store(false, std::memory_order_release);
        Renderer* renderer = _renderer;
        const bool begin   = !s_odFrameBegun;
        s_odRT->run([renderer, begin] {
            bool ok = true;
            if (begin)
            {
                PhaseMs ph(0);
                ok = renderer->beginFrame();
            }
            renderer->odRunPreTasks();
            s_odPreDone.store(true, std::memory_order_release);
            if (!ok)
                return;   // (no swapchain: nothing drawn - the batches are recycled at the finish)
            {
                PhaseMs ph(2);
                const auto r0 = std::chrono::steady_clock::now();
                renderer->odRenderBatches();
                g_axRenderQueueMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
            }
            {
                PhaseMs ph(3);
                renderer->endFrame();
            }
        });
    }
    else
    {
        // swap buffers
        if (_renderView)
        {
            PhaseMs2 ph2(3);
            _renderView->presentFrame();
        }

        {
            PhaseMs ph(3);
            _renderer->endFrame();
        }
    }

    if (_statsDisplay)
    {
#if !AX_STRIP_FPS
        calculateMPF();
#endif
    }
}

// OpenDash: GD "Smooth Fix" (game variable 0023, set by the game). GD CCApplication::run (PC libcocos2d
// 0x73794-0x737bc) snaps the frame delta to exactly the animation interval when it is within 10% of it.
bool g_axSmoothFix = true;
// OpenDash: a fixed frame delta (seconds, 0 = off) for tools/visual_compare.py - every frame advances
// exactly this much game time whatever the real frame time was (the GD side runs the same clock).
float g_axFixedDelta = 0.f;
// OpenDash: run the scheduler this many times per rendered frame (capture fast-forward), stopping early
// when g_axFrameRepeatStop says the frame just stepped must be the one drawn.
int g_axFrameRepeat = 1;
bool (*g_axFrameRepeatStop)() = nullptr;

void Director::calculateDeltaTime()
{
    // new delta time. Re-fixed issue #1277
    if (_nextDeltaTimeZero)
    {
        _deltaTime         = 1e-6f;
        s_axRawDt          = 1e-6;
        _nextDeltaTimeZero = false;
        _lastUpdate        = std::chrono::steady_clock::now();
    }
    else
    {
        // delta time may passed by invoke renderFrame(dt)
        if (!_deltaTimePassedByCaller)
        {
            // OpenDash: full clock precision in double, like GD CCApplication::run; truncating to whole microseconds
            // made the game run slow at high fps and slide against the display and the music.
            auto now    = std::chrono::steady_clock::now();
            _deltaTime  = static_cast<float>(std::chrono::duration<double>(now - _lastUpdate).count());
            _lastUpdate = now;
        }
        s_axRawDt  = g_axFixedDelta > 0.f ? (double)g_axFixedDelta : (double)MAX(0.f, _deltaTime);
        _deltaTime = MAX(1e-6f, _deltaTime);
        // Not for a delta measured from display refresh timestamps (web, iOS): snapping 3-refresh frames to 1/60
        // drifts from the music. Windows applies Smooth Fix in its platform loop, like GD CCApplication::run.
        if (g_axSmoothFix && !_deltaTimePassedByCaller && _animationInterval > 0.f &&
            std::fabs(_deltaTime - _animationInterval) <= _animationInterval * 0.1f)
            _deltaTime = _animationInterval;
        if (g_axFixedDelta > 0.f)
            _deltaTime = g_axFixedDelta;
    }

#if defined(_AX_DEBUG) && _AX_DEBUG
    // If we are debugging our code, prevent big delta time
    if (_deltaTime > 0.2f)
    {
        _deltaTime = 1 / 60.0f;
    }
#endif
}

float Director::getDeltaTime() const
{
    return _deltaTime;
}

void Director::setRenderView(RenderViewCore* renderView)
{
    AXASSERT(renderView, "RenderView should not be null");

    if (_renderView != renderView)
    {
        // Environment. Gather GPU info
        auto env = Environment::getInstance();
        env->gatherGPUInfo();
        auto windowPlatformName = kWindowPlatformNameMap[static_cast<int>(renderView->getWindowPlatform())];
        env->setValue("window.platform", Value{windowPlatformName});
        AXLOGI("{}\n", env->getInfo());

        if (_renderView)
            _renderView->release();
        _renderView = renderView;
        _renderView->retain();

        // set canvas size equals to designResolutionSize
        setCanvasSize(_renderView->getDesignResolutionSize());

        _renderer->init();

        if (_renderView)
        {
            setRenderDefaults();
        }

        _eventDispatcher->setEnabled(true);
    }
}

void Director::setCanvasSize(const Vec2& canvasSize)
{
    _canvasSizeInPoints   = canvasSize;
    _isStatusLabelUpdated = true;
}

TextureCache* Director::getTextureCache() const
{
    return _textureCache;
}

void Director::initTextureCache()
{
    _textureCache = new TextureCache();
}

void Director::destroyTextureCache()
{
    if (_textureCache)
    {
        _textureCache->waitForQuit();
        AX_SAFE_RELEASE_NULL(_textureCache);
    }
}

void Director::setViewport()
{
    if (_renderView)
    {
        _renderView->setViewportInPoints(0, 0, _canvasSizeInPoints.width, _canvasSizeInPoints.height);
    }
}

void Director::setNextDeltaTimeZero(bool nextDeltaTimeZero)
{
    _nextDeltaTimeZero = nextDeltaTimeZero;
}

//
// FIXME TODO
// Matrix code MUST NOT be part of the Director
// MUST BE moved outside.
// Why the Director must have this code ?
//
void Director::initMatrixStack()
{
    while (!_modelViewMatrixStack.empty())
    {
        _modelViewMatrixStack.pop();
    }

    while (!_projectionMatrixStack.empty())
    {
        _projectionMatrixStack.pop();
    }

    while (!_textureMatrixStack.empty())
    {
        _textureMatrixStack.pop();
    }

    _modelViewMatrixStack.push(Mat4::identity);
    _projectionMatrixStack.push(Mat4::identity);
    _textureMatrixStack.push(Mat4::identity);
}

void Director::resetMatrixStack()
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job's callbacks may read the stack - a deep job has none)
    initMatrixStack();
}

void Director::popMatrix(MATRIX_STACK_TYPE type)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job's callbacks may read the stack - a deep job has none)
    if (MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW == type)
    {
        _modelViewMatrixStack.pop();
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION == type)
    {
        _projectionMatrixStack.pop();
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_TEXTURE == type)
    {
        _textureMatrixStack.pop();
    }
    else
    {
        AXASSERT(false, "unknown matrix stack type");
    }
}

void Director::loadIdentityMatrix(MATRIX_STACK_TYPE type)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job's callbacks may read the stack - a deep job has none)
    if (MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW == type)
    {
        _modelViewMatrixStack.top() = Mat4::identity;
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION == type)
    {
        _projectionMatrixStack.top() = Mat4::identity;
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_TEXTURE == type)
    {
        _textureMatrixStack.top() = Mat4::identity;
    }
    else
    {
        AXASSERT(false, "unknown matrix stack type");
    }
}

void Director::loadMatrix(MATRIX_STACK_TYPE type, const Mat4& mat)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job's callbacks may read the stack - a deep job has none)
    if (MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW == type)
    {
        _modelViewMatrixStack.top() = mat;
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION == type)
    {
        _projectionMatrixStack.top() = mat;
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_TEXTURE == type)
    {
        _textureMatrixStack.top() = mat;
    }
    else
    {
        AXASSERT(false, "unknown matrix stack type");
    }
}

void Director::multiplyMatrix(MATRIX_STACK_TYPE type, const Mat4& mat)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job's callbacks may read the stack - a deep job has none)
    if (MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW == type)
    {
        _modelViewMatrixStack.top() *= mat;
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION == type)
    {
        _projectionMatrixStack.top() *= mat;
    }
    else if (MATRIX_STACK_TYPE::MATRIX_STACK_TEXTURE == type)
    {
        _textureMatrixStack.top() *= mat;
    }
    else
    {
        AXASSERT(false, "unknown matrix stack type");
    }
}

void Director::pushMatrix(MATRIX_STACK_TYPE type)
{
    odrt::joinIfMainShallow();   // (OpenDash render thread: a shallow job's callbacks may read the stack - a deep job has none)
    if (type == MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW)
    {
        _modelViewMatrixStack.push(_modelViewMatrixStack.top());
    }
    else if (type == MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION)
    {
        _projectionMatrixStack.push(_projectionMatrixStack.top());
    }
    else if (type == MATRIX_STACK_TYPE::MATRIX_STACK_TEXTURE)
    {
        _textureMatrixStack.push(_textureMatrixStack.top());
    }
    else
    {
        AXASSERT(false, "unknown matrix stack type");
    }
}

const Mat4& Director::getMatrix(MATRIX_STACK_TYPE type) const
{
    if (type == MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW)
    {
        return _modelViewMatrixStack.top();
    }
    else if (type == MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION)
    {
        return _projectionMatrixStack.top();
    }
    else if (type == MATRIX_STACK_TYPE::MATRIX_STACK_TEXTURE)
    {
        return _textureMatrixStack.top();
    }

    AXASSERT(false, "unknown matrix stack type, will return modelview matrix instead");
    return _modelViewMatrixStack.top();
}

void Director::setProjection(Projection projection)
{
    Vec2 size = _canvasSizeInPoints;

    if (size.width == 0 || size.height == 0)
    {
        AXLOGE("warning, Director::setProjection() failed because size is 0");
        return;
    }

    setViewport();

    switch (projection)
    {
    case Projection::_2D:
    {
        Mat4 orthoMatrix;
        Mat4::createOrthographicOffCenter(0, size.width, 0, size.height, -1024, 1024, &orthoMatrix);
        loadMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION, orthoMatrix);
        loadIdentityMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
        break;
    }

    case Projection::_3D:
    {
        float zeye = this->getZEye();

        Mat4 matrixPerspective, matrixLookup;

        // issue #1334
        Mat4::createPerspective(60, (float)size.width / size.height, 10, zeye + size.height / 2, &matrixPerspective);

        Vec3 eye(size.width / 2, size.height / 2, zeye), center(size.width / 2, size.height / 2, 0.0f),
            up(0.0f, 1.0f, 0.0f);
        Mat4::createLookAt(eye, center, up, &matrixLookup);
        Mat4 proj3d = matrixPerspective * matrixLookup;

        loadMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION, proj3d);
        loadIdentityMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
        break;
    }

    case Projection::CUSTOM:
        // Projection Delegate is no longer needed
        // since the event "PROJECTION CHANGED" is emitted
        break;

    default:
        AXLOGD("Director: unrecognized projection");
        break;
    }

    _projection = projection;

    _eventDispatcher->dispatchEvent(_eventProjectionChanged);
}

void Director::purgeCachedData()
{
    FontFNT::purgeCachedData();
    FontAtlasCache::purgeCachedData();

    if (s_SharedDirector->getRenderView())
    {
        SpriteFrameCache::getInstance()->removeUnusedSpriteFrames();
        _textureCache->removeUnusedTextures();

        // Note: some tests such as ActionsTest are leaking refcounted textures
        // There should be no test textures left in the cache
        AXLOGD("{}\n", _textureCache->getCachedTextureInfo());
    }
    FileUtils::getInstance()->purgeCachedEntries();
}

float Director::getZEye() const
{
    return (_canvasSizeInPoints.height / 1.154700538379252f);  //(2 * tanf(M_PI/6))
}

void Director::setClearColor(const Color& clearColor)
{
    _clearColor = clearColor;
}

static void getViewProjMatrix(Mat4* transformOut)
{
    if (nullptr == transformOut)
        return;

    Director* director = Director::getInstance();
    AXASSERT(nullptr != director, "Director is null when setting matrix stack");

    auto& projection = director->getMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION);
    auto& modelview  = director->getMatrix(MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
    *transformOut    = projection * modelview;
}

Vec2 Director::screenToWorld(const Vec2& screenPoint)
{
    auto& viewScale = _renderView->getScale();
    auto& vp        = _renderView->getViewportRect();

    // Convert screen point to Axmol 2D(UI) point
    float uiX = (screenPoint.x - vp.origin.x) / viewScale.x;
    float uiY = (screenPoint.y - vp.origin.y) / viewScale.y;

    Mat4 transform;
    getViewProjMatrix(&transform);

    Mat4 transformInv = transform.getInversed();

    // Calculate z=0 using -> transform*[0, 0, 0, 1]/w
    float zClip = transform.m[14] / transform.m[15];

    Vec2 designSize = _renderView->getDesignResolutionSize();
    Vec4 clipCoord(2.0f * uiX / designSize.width - 1.0f, 1.0f - 2.0f * uiY / designSize.height, zClip, 1);

    Vec4 uiPoint;
    transformInv.transformVector(clipCoord, &uiPoint);
    float factor = 1.0f / uiPoint.w;
    return Vec2{uiPoint.x * factor, uiPoint.y * factor};
}

Vec2 Director::worldToScreen(const Vec2& worldPoint)
{
    Mat4 transform;
    getViewProjMatrix(&transform);

    Vec4 clipCoord;
    // Need to calculate the zero depth from the transform.
    Vec4 worldCoord(worldPoint.x, worldPoint.y, 0.0, 1);
    transform.transformVector(worldCoord, &clipCoord);

    /*
    BUG-FIX #5506

    a = (Vx, Vy, Vz, 1)
    b = (a×M)T
    Out = 1 ⁄ bw(bx, by, bz)
    */

    clipCoord.x = clipCoord.x / clipCoord.w;
    clipCoord.y = clipCoord.y / clipCoord.w;
    clipCoord.z = clipCoord.z / clipCoord.w;

    Vec2 designSize = _renderView->getDesignResolutionSize();
    float factor    = 1.0f / worldCoord.w;
    float uiX       = designSize.width * (clipCoord.x * 0.5f + 0.5f) * factor;
    float uiY       = designSize.height * (-clipCoord.y * 0.5f + 0.5f) * factor;

    // Convert Axmol 2D(UI) coordinate to screen-coordinate
    auto& viewScale = _renderView->getScale();
    auto& vp        = _renderView->getViewportRect();
    return Vec2{uiX * viewScale.x + vp.origin.x, uiY * viewScale.y + vp.origin.y};
}

const Vec2& Director::getCanvasSize() const
{
    return _canvasSizeInPoints;
}

Vec2 Director::getCanvasSizeInPixels() const
{
    return Vec2(_canvasSizeInPoints.width * _contentScaleFactor, _canvasSizeInPoints.height * _contentScaleFactor);
}

Vec2 Director::getVisibleSize() const
{
    if (_renderView)
    {
        return _renderView->getVisibleSize();
    }
    else
    {
        return Vec2::zero;
    }
}

Vec2 Director::getVisibleOrigin() const
{
    if (_renderView)
    {
        return _renderView->getVisibleOrigin();
    }
    else
    {
        return Vec2::zero;
    }
}

Rect Director::getSafeAreaRect() const
{
    if (_renderView)
    {
        return _renderView->getSafeAreaRect();
    }
    else
    {
        return Rect::zero;
    }
}

// scene management

void Director::runWithScene(Scene* scene)
{
    AXASSERT(scene != nullptr,
             "This command can only be used to start the Director. There is already a scene present.");
    AXASSERT(_runningScene == nullptr, "_runningScene should be null");

    pushScene(scene);
    startAnimation();
}

void Director::replaceScene(Scene* scene)
{
    // AXASSERT(_runningScene, "Use runWithScene: instead to start the director");
    AXASSERT(scene != nullptr, "the scene should not be null");

    if (_runningScene == nullptr)
    {
        runWithScene(scene);
        return;
    }

    if (scene == _nextScene)
        return;

    if (_nextScene)
    {
        if (_nextScene->isRunning())
        {
            _nextScene->onExit();
        }
        if (_nextScene)
        {
            _nextScene->cleanup();
        }
        _nextScene = nullptr;
    }

    ssize_t index = _scenesStack.size() - 1;

    _sendCleanupToScene = true;
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
    if (sEngine)
    {
        sEngine->retainScriptObject(this, scene);
        sEngine->releaseScriptObject(this, _scenesStack.at(index));
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    _scenesStack.replace(index, scene);

    _nextScene = scene;
    if (!dynamic_cast<TransitionScene*>(scene))
        willSwitchToScene(scene);
}

void Director::pushScene(Scene* scene)
{
    AXASSERT(scene, "the scene should not null");

    _sendCleanupToScene = false;

#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
    if (sEngine)
    {
        sEngine->retainScriptObject(this, scene);
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    _scenesStack.pushBack(scene);
    _nextScene = scene;
    if (!dynamic_cast<TransitionScene*>(scene))
        willSwitchToScene(scene);
}

void Director::popScene()
{
    AXASSERT(_runningScene != nullptr, "running scene should not null");

#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
    if (sEngine)
    {
        sEngine->releaseScriptObject(this, _scenesStack.back());
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    _scenesStack.popBack();
    ssize_t c = _scenesStack.size();

    if (c == 0)
    {
        end();
    }
    else
    {
        _sendCleanupToScene = true;
        _nextScene          = _scenesStack.at(c - 1);
    }
}

void Director::popToRootScene()
{
    popToSceneStackLevel(1);
}

void Director::popToSceneStackLevel(int level)
{
    AXASSERT(_runningScene != nullptr, "A running Scene is needed");
    ssize_t c = _scenesStack.size();

    // level 0? -> end
    if (level == 0)
    {
        end();
        return;
    }

    // current level or lower -> nothing
    if (level >= c)
        return;

    auto firstOnStackScene = _scenesStack.back();
    if (firstOnStackScene == _runningScene)
    {
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
        auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
        if (sEngine)
        {
            sEngine->releaseScriptObject(this, _scenesStack.back());
        }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
        _scenesStack.popBack();
        --c;
    }

    // pop stack until reaching desired level
    while (c > level)
    {
        auto current = _scenesStack.back();

        if (current->isRunning())
        {
            current->onExit();
        }

        current->cleanup();
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
        auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
        if (sEngine)
        {
            sEngine->releaseScriptObject(this, _scenesStack.back());
        }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
        _scenesStack.popBack();
        --c;
    }

    _nextScene = _scenesStack.back();

    // cleanup running scene
    _sendCleanupToScene = true;
}

Scene* Director::popPreviousSceneOut()
{
    if (_nextScene)
    {
        return nullptr;
    }

    const auto numScenes = _scenesStack.size();

    if (numScenes < 2)
    {
        return nullptr;
    }

    const auto previousSceneIndex = numScenes - 2;

    auto previousScene = _scenesStack.at(previousSceneIndex);
    previousScene->retain();
    previousScene->autorelease();

#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
    if (sEngine)
    {
        sEngine->releaseScriptObject(this, previousScene);
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS

    _scenesStack.erase(previousSceneIndex);

    return previousScene;
}

void Director::end()
{
    auto app = Application::getInstance();
    if (app)
        app->applicationWillQuit();
    _cleanupDirectorInNextLoop = true;
}

void Director::restart()
{
    _restartDirectorInNextLoop = true;
}

void Director::reset()
{
    odJoinRenderJob();
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS

    if (_runningScene)
    {
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
        if (sEngine)
        {
            sEngine->releaseScriptObject(this, _runningScene);
        }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
        _runningScene->onExit();

        // Ensure incoming scene is correctly deactivated if the
        // director is reset during a scene transition
        auto transition = dynamic_cast<TransitionScene*>(_runningScene);
        if (transition)
            transition->getInScene()->onExit();

        _runningScene->cleanup();
        _runningScene->release();
    }

    _runningScene = nullptr;
    _nextScene    = nullptr;

    _eventDispatcher->dispatchEvent(_eventDirectorReset);

#if defined(AX_ENABLE_AUDIO)
    // Fix github issue: https://github.com/axmolengine/axmol/issues/550
    // !!!The AudioEngine hold scheduler must end before Director destroyed, otherwise, just lead app crash
    AudioEngine::end();
#endif

    // cleanup scheduler
    getScheduler()->unscheduleAll();

    if (_notificationNode)
    {
        _notificationNode->onExit();
        _notificationNode->cleanup();
        _notificationNode->release();
    }

    _notificationNode = nullptr;

    // remove all objects, but don't release it.
    // runWithScene might be executed after 'end'.
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    if (sEngine)
    {
        for (const auto& scene : _scenesStack)
        {
            if (scene)
                sEngine->releaseScriptObject(this, scene);
        }
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS

    while (!_scenesStack.empty())
    {
        _scenesStack.popBack();
    }

    stopAnimation();

    AX_SAFE_RELEASE_NULL(_FPSLabel);
    AX_SAFE_RELEASE_NULL(_drawnBatchesLabel);
    AX_SAFE_RELEASE_NULL(_drawnVerticesLabel);
    _isStatusLabelUpdated = true;

    // purge bitmap cache
    FontFNT::purgeCachedData();
    FontAtlasCache::purgeCachedData();

    FontFreeType::shutdownFreeType();

    // purge all managed caches
    AnimationCache::destroyInstance();
    SpriteFrameCache::destroyInstance();
    FileUtils::destroyInstance();

    ProgramStateRegistry::destroyInstance();

    // axmol specific data structures
    UserDefault::destroyInstance();
    resetMatrixStack();

    destroyTextureCache();

#if defined(AX_ENABLE_3D)
    VertexInputBinding::purgeCache();
    MeshDataCache::destroyInstance();
    MeshMaterial::releaseBuiltInMaterial();
    MeshMaterial::releaseCachedMaterial();
#endif

    rhi::SamplerCache::destroyInstance();
}

void Director::cleanupDirector()
{
    reset();

    _eventDispatcher->dispatchEvent(_eventBeforeGfxDrop);

    // Before destory RHI, clear current pool once
    PoolManager::getInstance()->getCurrentPool()->clear();

    // If any graphics resources not cleanup or leaked, will crash on linux when destroy graphics context,
    // so we should cleanup any graphics resources.
    AX_SAFE_DELETE(_renderer);

    ProgramManager::destroyInstance();
    VertexLayoutManager::destroyInstance();

    rhi::DriverContext::destroyCurrentDriver();

    if (_renderView)
    {
        _renderView->end();
        _renderView = nullptr;
    }

    _eventDispatcher->dispatchEvent(_eventAfterGfxDrop);

#if AX_TARGET_PLATFORM == AX_PLATFORM_IOS || AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID
    utils::killCurrentProcess();
#endif
}

void Director::restartDirector()
{
    reset();

    // Texture cache need to be reinitialized
    initTextureCache();

    // Reschedule for action manager
    getScheduler()->scheduleUpdate(getActionManager(), Scheduler::PRIORITY_SYSTEM, false);

    // release the objects
    PoolManager::getInstance()->getCurrentPool()->clear();

    // Restart animation
    startAnimation();

    // Real restart in script level
#if AX_ENABLE_SCRIPT_BINDING
    ScriptEvent scriptEvent(kRestartGame, nullptr);
    ScriptEngineManager::sendEventToLua(scriptEvent);
#endif

    setRenderDefaults();

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    // listen the event that renderer was recreated on Android/WP8
    _rendererRecreatedListener = CustomEventListener::create(EVENT_RENDERER_RECREATED, [this](CustomEvent*) {
        _isStatusLabelUpdated = true;  // Force recreation of textures
    });

    _eventDispatcher->addEventListenerWithFixedPriority(_rendererRecreatedListener, -1);
#endif
}

void Director::setNextScene()
{
    _eventDispatcher->dispatchEvent(_beforeSetNextScene);

    auto outgoingScene = _runningScene;
    _runningScene      = _nextScene;
    _nextScene         = nullptr;

    bool outgoingSceneIsTransition = dynamic_cast<TransitionScene*>(outgoingScene) != nullptr;

    if (outgoingScene)
    {
        bool incomingSceneIsTransition = dynamic_cast<TransitionScene*>(_runningScene) != nullptr;

        // If it is not a transition, call onExit/cleanup
        if (!incomingSceneIsTransition)
        {
            outgoingScene->onExitTransitionDidStart();
            outgoingScene->onExit();

            // issue #709. the root node (scene) should receive the cleanup message too
            // otherwise it might be leaked.
            if (_sendCleanupToScene)
            {
                outgoingScene->cleanup();
            }
        }

        outgoingScene->release();
    }

    if (_runningScene)
    {
        _runningScene->retain();

        if (!outgoingSceneIsTransition)
        {
            _runningScene->onEnter();
            _runningScene->onEnterTransitionDidFinish();
        }
    }

    _eventDispatcher->dispatchEvent(_afterSetNextScene);
}

void Director::pause()
{
    if (_paused)
    {
        return;
    }

    _oldAnimationInterval = _animationInterval;

#if AX_REDUCE_PAUSED_CPU_USAGE
    // when paused, don't consume CPU
    setAnimationInterval(1 / 4.0, SetIntervalReason::BY_DIRECTOR_PAUSE);
#endif
    _paused = true;
}

void Director::resume()
{
    if (!_paused)
    {
        return;
    }

#if AX_REDUCE_PAUSED_CPU_USAGE
    setAnimationInterval(_oldAnimationInterval, SetIntervalReason::BY_ENGINE);
#endif

    _paused    = false;
    _deltaTime = 1e-6f;
    // fix issue #3509, skip one fps to avoid incorrect time calculation.
    setNextDeltaTimeZero(true);
}

void Director::updateFrameRate()
{
    // Frame rate should be the real value of current frame.
    _frameRate = 1.0f / _deltaTime;
}

#if !AX_STRIP_FPS

// display the FPS using a LabelAtlas
// updates the FPS every frame
void Director::showStats()
{
    if (_isStatusLabelUpdated)
    {
        createStatsLabel();
        _isStatusLabelUpdated = false;
    }

    static uint32_t prevCalls = 0;
    static uint32_t prevVerts = 0;

    ++_frames;
    _accumDt += _deltaTime;

    if (_statsDisplay && _FPSLabel && _drawnBatchesLabel && _drawnVerticesLabel)
    {
        char buffer[30];

        // Probably we don't need this anymore since
        // the framerate is using a low-pass filter
        // to make the FPS stable
        if (_accumDt > AX_DIRECTOR_STATS_INTERVAL)
        {
            auto msg = fmt::format_to_z(buffer, "{:.1f} / {:.3f}", _frames / _accumDt, _secondsPerFrame);
            _FPSLabel->setString(msg);
            _accumDt = 0;
            _frames  = 0;
        }

        auto currentCalls = (uint32_t)_renderer->getDrawnBatches();
        auto currentVerts = (uint32_t)_renderer->getDrawnVertices();
        if (currentCalls != prevCalls)
        {
            auto msg = fmt::format_to_z(buffer, "Draw calls:{:6d}", currentCalls);
            _drawnBatchesLabel->setString(msg);
            prevCalls = currentCalls;
        }

        if (currentVerts != prevVerts)
        {
            auto msg = fmt::format_to_z(buffer, "Vertices:  {:6d}", currentVerts);
            _drawnVerticesLabel->setString(msg);
            prevVerts = currentVerts;
        }

        const Mat4& identity = Mat4::identity;
        _drawnVerticesLabel->visit(_renderer, identity, 0);
        _drawnBatchesLabel->visit(_renderer, identity, 0);
        _FPSLabel->visit(_renderer, identity, 0);
    }
}

void Director::calculateMPF()
{
    static float prevSecondsPerFrame = 0;
    static const float MPF_FILTER    = 0.10f;

    _secondsPerFrame    = _deltaTime * MPF_FILTER + (1 - MPF_FILTER) * prevSecondsPerFrame;
    prevSecondsPerFrame = _secondsPerFrame;
}

// returns the FPS image data pointer and len
void Director::getFPSImageData(unsigned char** datapointer, ssize_t* length)
{
    // FIXME: fixed me if it should be used
    *datapointer = ax_fps_images_png;
    *length      = ax_fps_images_len();
}

void Director::createStatsLabel()
{
    Texture2D* texture             = nullptr;
    std::string fpsString          = "00.0";
    std::string drawBatchString    = "000";
    std::string drawVerticesString = "00000";
    if (_FPSLabel)
    {
        fpsString          = _FPSLabel->getString();
        drawBatchString    = _drawnBatchesLabel->getString();
        drawVerticesString = _drawnVerticesLabel->getString();

        AX_SAFE_RELEASE_NULL(_FPSLabel);
        AX_SAFE_RELEASE_NULL(_drawnBatchesLabel);
        AX_SAFE_RELEASE_NULL(_drawnVerticesLabel);
        _textureCache->removeTextureForKey("/ax_fps_images");
        FileUtils::getInstance()->purgeCachedEntries();
    }

    unsigned char* data = nullptr;
    ssize_t dataLength  = 0;
    getFPSImageData(&data, &dataLength);

    Image* image = new Image();
    bool isOK    = image->initWithImageData(data, dataLength, false);
    if (!isOK)
    {
        delete image;
        AXLOGE("{}", "Fails: init fps_images");
        return;
    }

    texture = _textureCache->addImage(image, "/ax_fps_images");
    AX_SAFE_RELEASE(image);

    /*
     We want to use an image which is stored in the file named ccFPSImage.c
     for any design resolutions and all resource resolutions.

     To achieve this, we need to ignore 'contentScaleFactor' in 'AtlasNode' and 'LabelAtlas'.
     So I added a new method called 'setIgnoreContentScaleFactor' for 'AtlasNode',
     this is not exposed to game developers, it's only used for displaying FPS now.
     */
    float scaleFactor = 1 / AX_CONTENT_SCALE_FACTOR();

    _FPSLabel = LabelAtlas::create(fpsString, texture, 12, 32, '.');
    _FPSLabel->retain();
    _FPSLabel->setIgnoreContentScaleFactor(true);
    _FPSLabel->setScale(scaleFactor);

    _drawnBatchesLabel = LabelAtlas::create(drawBatchString, texture, 12, 32, '.');
    _drawnBatchesLabel->retain();
    _drawnBatchesLabel->setIgnoreContentScaleFactor(true);
    _drawnBatchesLabel->setScale(scaleFactor);

    _drawnVerticesLabel = LabelAtlas::create(drawVerticesString, texture, 12, 32, '.');
    _drawnVerticesLabel->retain();
    _drawnVerticesLabel->setIgnoreContentScaleFactor(true);
    _drawnVerticesLabel->setScale(scaleFactor);

    setStatsAnchor();
}

void Director::setStatsAnchor(AnchorPreset anchor)
{
    if (!_statsDisplay)
        return;

    // Initialize stat counters
    if (!_FPSLabel)
        showStats();

    {
        static Vec2 _fpsPosition = {0, 0};
        auto safeOrigin          = getSafeAreaRect().origin;
        auto safeSize            = getSafeAreaRect().size;
        const int height_spacing = (int)(22 / AX_CONTENT_SCALE_FACTOR());

        switch (anchor)
        {
        case AnchorPreset::BOTTOM_LEFT:
            _fpsPosition = Vec2(0, 0);
            _drawnVerticesLabel->setAnchorPoint({0, 0});
            _drawnBatchesLabel->setAnchorPoint({0, 0});
            _FPSLabel->setAnchorPoint({0, 0});
            break;
        case AnchorPreset::CENTER_LEFT:
            _fpsPosition = Vec2(0, safeSize.height / 2 - height_spacing * 1.5);
            _drawnVerticesLabel->setAnchorPoint({0, 0.0});
            _drawnBatchesLabel->setAnchorPoint({0, 0.0});
            _FPSLabel->setAnchorPoint({0, 0});
            break;
        case AnchorPreset::TOP_LEFT:
            _fpsPosition = Vec2(0, safeSize.height - height_spacing * 3);
            _drawnVerticesLabel->setAnchorPoint({0, 0});
            _drawnBatchesLabel->setAnchorPoint({0, 0});
            _FPSLabel->setAnchorPoint({0, 0});
            break;
        case AnchorPreset::BOTTOM_RIGHT:
            _fpsPosition = Vec2(safeSize.width, 0);
            _drawnVerticesLabel->setAnchorPoint({1, 0});
            _drawnBatchesLabel->setAnchorPoint({1, 0});
            _FPSLabel->setAnchorPoint({1, 0});
            break;
        case AnchorPreset::CENTER_RIGHT:
            _fpsPosition = Vec2(safeSize.width, safeSize.height / 2 - height_spacing * 1.5);
            _drawnVerticesLabel->setAnchorPoint({1, 0.0});
            _drawnBatchesLabel->setAnchorPoint({1, 0.0});
            _FPSLabel->setAnchorPoint({1, 0.0});
            break;
        case AnchorPreset::TOP_RIGHT:
            _fpsPosition = Vec2(safeSize.width, safeSize.height - height_spacing * 3);
            _drawnVerticesLabel->setAnchorPoint({1, 0});
            _drawnBatchesLabel->setAnchorPoint({1, 0});
            _FPSLabel->setAnchorPoint({1, 0});
            break;
        case AnchorPreset::BOTTOM_CENTER:
            _fpsPosition = Vec2(safeSize.width / 2, 0);
            _drawnVerticesLabel->setAnchorPoint({0.5, 0});
            _drawnBatchesLabel->setAnchorPoint({0.5, 0});
            _FPSLabel->setAnchorPoint({0.5, 0});
            break;
        case AnchorPreset::CENTER:
            _fpsPosition = Vec2(safeSize.width / 2, safeSize.height / 2 - height_spacing * 1.5);
            _drawnVerticesLabel->setAnchorPoint({0.5, 0.0});
            _drawnBatchesLabel->setAnchorPoint({0.5, 0.0});
            _FPSLabel->setAnchorPoint({0.5, 0.0});
            break;
        case AnchorPreset::TOP_CENTER:
            _fpsPosition = Vec2(safeSize.width / 2, safeSize.height - height_spacing * 3);
            _drawnVerticesLabel->setAnchorPoint({0.5, 0});
            _drawnBatchesLabel->setAnchorPoint({0.5, 0});
            _FPSLabel->setAnchorPoint({0.5, 0});
            break;
        default:  // FPSPosition::BOTTOM_LEFT
            _fpsPosition = Vec2(0, 0);
            _drawnVerticesLabel->setAnchorPoint({0, 0});
            _drawnBatchesLabel->setAnchorPoint({0, 0});
            _FPSLabel->setAnchorPoint({0, 0});
            break;
        }

        _drawnVerticesLabel->setPosition(Vec2(0, height_spacing * 2.0f) + _fpsPosition + safeOrigin);
        _drawnBatchesLabel->setPosition(Vec2(0, height_spacing * 1.0f) + _fpsPosition + safeOrigin);
        _FPSLabel->setPosition(Vec2(0, height_spacing * 0.0f) + _fpsPosition + safeOrigin);
    }
}

#endif  // #if !AX_STRIP_FPS

void Director::setContentScaleFactor(float scaleFactor)
{
    if (scaleFactor != _contentScaleFactor)
    {
        _contentScaleFactor   = scaleFactor;
        _isStatusLabelUpdated = true;
    }
}

void Director::setNotificationNode(Node* node)
{
    if (_notificationNode != nullptr)
    {
        _notificationNode->onExitTransitionDidStart();
        _notificationNode->onExit();
        _notificationNode->cleanup();
    }
    AX_SAFE_RELEASE(_notificationNode);

    _notificationNode = node;
    if (node == nullptr)
        return;
    _notificationNode->onEnter();
    _notificationNode->onEnterTransitionDidFinish();
    AX_SAFE_RETAIN(_notificationNode);
}

void Director::setScheduler(Scheduler* scheduler)
{
    if (_scheduler != scheduler)
    {
        AX_SAFE_RETAIN(scheduler);
        AX_SAFE_RELEASE(_scheduler);
        _scheduler = scheduler;
    }
}

JobHandle Director::runAsync(std::function<void()> task, std::function<void()> done)
{
    if (!task)
        return {};

    return _jobSystem->enqueue([task = std::move(task), done = std::move(done), this]() mutable {
        task();
        if (done)
            this->postTask(std::move(done));
    });
}

void Director::setActionManager(ActionManager* actionManager)
{
    if (_actionManager != actionManager)
    {
        AX_SAFE_RETAIN(actionManager);
        AX_SAFE_RELEASE(_actionManager);
        _actionManager = actionManager;
    }
}

void Director::setEventDispatcher(EventDispatcher* dispatcher)
{
    assert(dispatcher);
    if (!dispatcher)
        return;
    if (_eventDispatcher != dispatcher)
    {
        AX_SAFE_RETAIN(dispatcher);
        AX_SAFE_RELEASE(_eventDispatcher);
        _eventDispatcher = dispatcher;
    }
}

void Director::startAnimation()
{
    startAnimation(SetIntervalReason::BY_ENGINE);
}

void Director::startAnimation(SetIntervalReason reason)
{
    _lastUpdate = std::chrono::steady_clock::now();

    _invalid = false;

    _axmol_thread_id = std::this_thread::get_id();

    Application::getInstance()->setAnimationInterval(_animationInterval);

    // fix issue #3509, skip one fps to avoid incorrect time calculation.
    setNextDeltaTimeZero(true);
}

void Director::postTask(std::function<void()> task, TaskTiming timing)
{
    if (!task) [[unlikely]]
        return;

    if (timing == TaskTiming::NextUpdate)
        _nextUpdateTasks.enqueue(std::move(task));
    else
    {
        _frameBoundaryTasks.enqueue(std::move(task));
        ApplicationCore* axmolApp = Application::getInstance();
        axmolApp->postBoundaryTaskSignal();
    }
}

void Director::clearPendingTasks(TaskTiming timing)
{
    FrameTaskQueue dummyQueue;
    if (timing == TaskTiming::NextUpdate)
        _nextUpdateTasks.swap(dummyQueue);
    else
        _frameBoundaryTasks.swap(dummyQueue);
}

void Director::performFrameBoundaryTasks()
{
    performFrameTasks(_frameBoundaryTasks);
}

void Director::performFrameTasks(FrameTaskQueue& frameTasks)
{
    size_t count = frameTasks.size_approx();
    if (count > 0)
    {
        std::function<void()> op;
        while (count-- > 0 && frameTasks.try_dequeue(op))
        {
            op();
            op = nullptr;
        }
    }
}

void Director::renderFrame()
{
    if (_cleanupDirectorInNextLoop)
    {
        _cleanupDirectorInNextLoop = false;
        cleanupDirector();
    }
    else if (_restartDirectorInNextLoop)
    {
        _restartDirectorInNextLoop = false;
        restartDirector();
    }
    else if (!_invalid)
    {
        drawScene();

        // release the objects
        PoolManager::getInstance()->getCurrentPool()->clear();
    }
}

void Director::renderFrame(float dt)
{
    _deltaTime               = dt;
    _deltaTimePassedByCaller = true;
    renderFrame();
}

void Director::stopAnimation()
{
    _invalid = true;
}

void Director::setAnimationInterval(float interval)
{
    setAnimationInterval(interval, SetIntervalReason::BY_GAME);
}

void Director::setAnimationInterval(float interval, SetIntervalReason reason)
{
    _animationInterval = interval;
    if (!_invalid)
    {
        stopAnimation();
        startAnimation(reason);
    }
}

}  // namespace ax
