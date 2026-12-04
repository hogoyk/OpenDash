/****************************************************************************
Copyright (c) 2010-2012 cocos2d-x.org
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
#include "axmol/platform/Application.h"
#include "axmol/base/Director.h"
#include "axmol/base/LatencyProbe.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <intrin.h>
#include <mutex>
#include <thread>
#include "axmol/platform/FileUtils.h"
#include <shellapi.h>
#include <WinVer.h>
#include <timeapi.h>

#include "yasio/wtimer_hres.hpp"

#include "ntcvt/ntcvt.hpp"
#include <combaseapi.h>
#include <dxgi.h>
#pragma comment(lib, "dxgi.lib")

/**
@brief    This function change the PVRFrame show/hide setting in register.
@param  bEnable If true show the PVRFrame window, otherwise hide.
*/
static void PVRFrameEnableControlWindow(bool bEnable);

namespace ax
{

extern bool g_axSmoothFix;   // (Director.cpp: GD Smooth Fix, game variable 0023)
extern bool g_axFrameLatencyFeedback;   // (Director.cpp: the backend tracks frames to the screen itself)
extern bool g_axLatencyDrainRequest;    // (Director.cpp)
extern double g_axGpuFrameSec;          // (Director.cpp: a recent frame's GPU time)

// OpenDash: the DXGI output showing the monitor; its vblank paces a vsync loop where there is no Vulkan present wait
// (Intel queues ~3 frames behind a FIFO swapchain and releases images early: the acquire alone runs 3-4 refreshes ahead).
static IDXGIOutput* findVblankOutput(HMONITOR monitor)
{
    if (!monitor)
        return nullptr;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
        return nullptr;
    IDXGIOutput* found = nullptr;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT a = 0; !found && factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; ++a)
    {
        IDXGIOutput* output = nullptr;
        for (UINT o = 0; !found && adapter->EnumOutputs(o, &output) != DXGI_ERROR_NOT_FOUND; ++o)
        {
            DXGI_OUTPUT_DESC desc{};
            if (SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == monitor)
                found = output;
            else
                output->Release();
        }
        adapter->Release();
    }
    factory->Release();
    return found;
}

extern bool g_axDrawDivide;          // (Director.cpp: OpenDash option 9005)
extern bool g_axDrawDivideActive;    // (Director.cpp: in effect - set here)
extern bool g_axFrameWillDraw;       // (Director.cpp: this loop draws - set here before renderFrame)
extern bool g_axLoopIdleSkipped;
extern bool g_axLoopSkipped;          // (Director.cpp: the last loop skipped its update)
extern double g_axLoopIdleSec;        // (Director.cpp: the game's time to its next step, from the skipped loop's start)
extern unsigned g_axLoopsSinceDraw;   // (Director.cpp: the FPS label's loop count)
extern unsigned g_axRateLoops;        // (Director.cpp: OPENDASH_LOOPRATE's loop count)
extern std::atomic<double> g_axPresentDoneSec;   // (Director.cpp: the last present call's return, steady clock s)
extern double g_axPhaseMs[4];         // (Director.cpp: drawScene's phase times, ms, while g_axPhaseTiming)
extern bool g_axPhaseTiming;

// OpenDash Draw Divide: vblanks timed by a thread blocked in IDXGIOutput::WaitForVBlank (any GPU); the period is an EMA of
// the intervals, since the mode's whole Hz is not the panel's.
struct VblankClock
{
    struct Snap
    {
        LONGLONG last = 0;     // QPC of the newest vblank seen (0 = none yet)
        uint64_t count = 0;    // its running number
        double period = 0.0;   // QPC ticks
    };
    std::mutex m;
    std::condition_variable cv;
    std::thread th;
    IDXGIOutput* out = nullptr;   // (own reference)
    bool want = false, quit = false;
    Snap snap;

    void setOutput(IDXGIOutput* o, double periodQpc)
    {
        std::lock_guard<std::mutex> lk(m);
        if (out)
            out->Release();
        out = o;
        if (out)
            out->AddRef();
        snap = Snap{0, 0, periodQpc};
        cv.notify_all();
    }
    void enable(bool on)
    {
        std::lock_guard<std::mutex> lk(m);
        if (on == want)
            return;
        want = on;
        snap.last = 0;
        if (on && !th.joinable())
            th = std::thread([this] { loop(); });
        cv.notify_all();
    }
    Snap get()
    {
        std::lock_guard<std::mutex> lk(m);
        return snap;
    }
    void loop()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        LONGLONG prev = 0;
        for (;;)
        {
            IDXGIOutput* o = nullptr;
            {
                std::unique_lock<std::mutex> lk(m);
                cv.wait(lk, [&] { return quit || (want && out); });
                if (quit)
                    return;
                o = out;
                o->AddRef();
            }
            const HRESULT hr = o->WaitForVBlank();
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            o->Release();
            std::lock_guard<std::mutex> lk(m);
            if (FAILED(hr) || !want || o != out)
            {
                prev      = 0;
                snap.last = 0;
                if (FAILED(hr))
                    Sleep(1);
                continue;
            }
            double p = snap.period;
            long long n = 1;
            if (prev && p > 0.0)
            {
                const double d = (double)(t.QuadPart - prev);
                if (d < 0.25 * p)   // (returned at once: no vblank there - a display asleep)
                {
                    Sleep(1);
                    continue;
                }
                n = std::max(1LL, std::llround(d / p));
                const double one = d / (double)n;
                if (n <= 4 && one > 0.5 * p && one < 1.5 * p)
                    snap.period = p + 0.02 * (one - p);
            }
            prev = t.QuadPart;
            snap.count += (uint64_t)n;
            snap.last = t.QuadPart;
        }
    }
    ~VblankClock()
    {
        {
            std::lock_guard<std::mutex> lk(m);
            quit = true;
            cv.notify_all();
        }
        if (th.joinable())
            th.join();
        if (out)
            out->Release();
    }
};

Application::Application() : _instance(nullptr), _accelTable(nullptr)
{
    _instance                   = GetModuleHandle(nullptr);
    _animationInterval.QuadPart = 0;
    AX_ASSERT(!s_axmolApp);
    s_axmolApp = this;
}

Application::~Application()
{
    AX_ASSERT(this == s_axmolApp);
    s_axmolApp = nullptr;
}

int Application::run()
{
    // On Win32 builds, the axmol rendering thread also serves as the program main thread.
    // It owns the native render window (HWND) and runs the message loop.
    // This thread should be initialized as STA (COINIT_APARTMENTTHREADED) to support
    // both the window message loop and COM-based UI components such as WebView2.
    std::ignore = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    PVRFrameEnableControlWindow(false);

    ///////////////////////////////////////////////////////////////////////////
    /////////////// changing timer resolution
    ///////////////////////////////////////////////////////////////////////////
    yasio::wtimer_hres __timer_hres_main;  // 1 millisecond target resolution

    // Main message loop:
    LARGE_INTEGER nLast;
    LARGE_INTEGER nNow;

    QueryPerformanceCounter(&nLast);

    initContextAttrs();

    // Initialize instance and axmol.
    if (!applicationDidFinishLaunching())
    {
        return 1;
    }

    auto director   = Director::getInstance();
    auto renderView = director->getRenderView();

    // Retain renderView to avoid renderView being released in the while loop
    renderView->retain();

    LONGLONG interval = 0LL;

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);

    // OpenDash: the frame pacing of GD's CCApplication::run (PC libcocos2d 0x75e30). Vsync on: the swapchain alone paces (GD's
    // timer fallback above 1.2 x refresh, +0xd3, is skipped). Off: a timer for all but the last ~0.6 ms, then spin.
    HANDLE waitTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    bool vsyncWas      = !getContextAttrs().vsync;
    bool forceTimer    = false;
    LONGLONG refreshQpc = 0;
    double refreshSec   = 0.0;
    double vsyncPeriod  = 0.0;   // the measured refresh period (the mode's whole Hz is not the panel's: 240 vs 240.1)
    double vsyncCarry   = 0.0;
    HMONITOR monitor    = nullptr;
    IDXGIOutput* vblankOutput = nullptr;
    const char* vbEnv         = std::getenv("AX_VBLANK_WAIT");   // 0 = off (tests)
    const bool vblankWait     = !(vbEnv && vbEnv[0] == '0');
    const bool vblankForce    = vbEnv && vbEnv[0] == '2';     // 2 = even with present wait (tests)
    // Frames too heavy for one refresh are paced by the swapchain alone ("skip" mode: a vblank wait would halve the frame
    // rate); the driver's queue refills then, so going back sits out a few refreshes first.
    bool vblankSkipping = false;
    int heavyFrames     = 0;      // waited frames over 3/4 of a refresh from their vblank to the next loop (CPU + GPU
                                  // back pressure), minus the light ones: a sustained run, not one long frame (level load)
    double skipCpu      = 0.0;    // EMA (skipping): a frame's time minus its frame-latency wait (the CPU's own part)
    int skipLeft = 0, skipFor = 120, waitedFrames = 0;
    bool drain = false;   // sit out a few refreshes before the next frame (the queue may have filled meanwhile)
    LARGE_INTEGER vblankDone{}, loopPrev{};
    double latencyWaitSec = 0.0;
    int fpsFrames       = 0;
    double fpsTime      = 0.0;
    // OpenDash Draw Divide (g_axDrawDivide): the loop due at vblank minus the lead (loop time to present return, GPU time,
    // margin) draws; a late previous frame skips that vblank and widens the margin. No vblank clock: summed delta >= a refresh.
    VblankClock vclock;
    bool divideWas       = false;
    double divCost       = 0.002;    // s: a drawn loop's start to its present returning
    double divMargin     = 0.001;    // s
    int divClean         = 0;
    int divLate          = 0;        // vblanks skipped in a row (the display is not taking frames: minimized)
    uint64_t divDoneFor  = 0;        // the vblank the newest drawn (or skipped) frame was for
    double divDrawStart  = 0.0;      // steady s: the last drawn loop's start (0 = its present already measured)
    double divAccum      = 0.0;      // (no clock) the summed delta since the last drawn frame
    double divTargetVb   = 0.0;      // steady s: the vblank the last drawn frame was for (just-in-time vsync)
    bool divSkipNext     = false;    // (no frame feedback) a late frame: let the next vblank pass, the queue drains
    const auto steadySec = [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    // the drawn frame's present has returned: its cost (start -> present returned), and whether it missed its vblank
    const auto measureDrawn = [&](double refresh) {
        const double pd = g_axPresentDoneSec.load(std::memory_order_relaxed);
        if (divDrawStart <= 0.0 || pd <= divDrawStart)
            return;
        // (a frame longer than a refresh is a hitch - a level load, a scene change - not what the next costs)
        const double c = pd - divDrawStart;
        if (c < refresh)
            divCost += (c > divCost ? 0.25 : 0.02) * (c - divCost);
        if (divTargetVb > 0.0 && pd > divTargetVb)
        {
            divMargin = std::min(divMargin + 0.0005, 0.9 * refresh);   // (hybrid laptops: ~3.5 ms from present to screen)
            divClean  = 0;
            if (!g_axFrameLatencyFeedback)
                divSkipNext = true;
        }
        divDrawStart = 0.0;
        divTargetVb  = 0.0;
    };
    // sleep until `sec` from now: the high-resolution timer for all but the last 0.6 ms, then spin
    const auto sleepFor = [&](double sec) {
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        const LONGLONG until = a.QuadPart + (LONGLONG)(sec * (double)freq.QuadPart);
        const double coarse  = sec - 0.0006;
        if (coarse > 0.0 && waitTimer)
        {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)(coarse * 1e7);   // relative, 100 ns
            if (SetWaitableTimer(waitTimer, &due, 0, nullptr, nullptr, FALSE))
                WaitForSingleObject(waitTimer, INFINITE);
        }
        do
        {
            YieldProcessor();
            QueryPerformanceCounter(&b);
        } while (b.QuadPart < until);
    };
    // OpenDash just-in-time vsync pacing (AX_JIT_PACING=1; off = the pacing below): with vsync, a frame starts at the
    // next vblank minus the Draw Divide lead, not right after the previous one, so its input is fresher.
    const char* jitEnv     = std::getenv("AX_JIT_PACING");
    const bool jitEnabled  = jitEnv && jitEnv[0] == '1';   // OFF by default: no gain measured on hybrid graphics (3.5 ms present -> screen)
    bool jitWas            = false;
    bool clockOn           = false;
    auto updateRefresh = [&]() {
        // updateVerticalSync: the refresh rate of the window's monitor
        HWND hwnd   = static_cast<HWND>(renderView->getNativeWindow());
        monitor     = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : nullptr;
        DWORD hz    = 0;
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        if (monitor && GetMonitorInfoW(monitor, &mi))
        {
            DEVMODEW dm{};
            dm.dmSize = sizeof(dm);
            if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm))
                hz = dm.dmDisplayFrequency;
        }
        if (hz <= 1)
            hz = 60;
        refreshSec = 1.0 / (double)hz;
        if (vblankOutput)
            vblankOutput->Release();
        vblankOutput = vblankWait ? findVblankOutput(monitor) : nullptr;
        refreshQpc = (LONGLONG)((double)freq.QuadPart * refreshSec);
        vsyncPeriod = refreshSec;
        vsyncCarry  = 0.0;
        fpsFrames  = 0;
        fpsTime    = 0.0;
        forceTimer = false;
        vclock.setOutput(vblankOutput, (double)refreshQpc);
        divDoneFor = 0;
    };

    // AX_LOOPLOG=<file> (stutter probe): per loop pass the time (us) in the vblank block, waitFrameLatency, the frame
    // boundary tasks, the 0.5 s fps check, renderFrame and pollEvents
    static FILE* loopLog = [] { const char* p = std::getenv("AX_LOOPLOG"); return p ? std::fopen(p, "w") : nullptr; }();
    if (loopLog)
        g_axPhaseTiming = true;
    // Draw Divide's idle loops (g_axLoopSkipped): use the TSC as clock only where invariant (CPUID 0x80000007 EDX bit 8);
    // its rate against QPC is measured over the run from this pair.
    const bool tscUsable = [] {
        const char* e = std::getenv("AX_IDLE_QPC");
        if (e && e[0] == '1')
            return false;
        int r[4]{};
        __cpuid(r, (int)0x80000000);
        if ((unsigned)r[0] < 0x80000007u)
            return false;
        __cpuid(r, (int)0x80000007);
        return (r[3] & (1 << 8)) != 0;
    }();
    LARGE_INTEGER tscCalQ;
    QueryPerformanceCounter(&tscCalQ);
    const LONGLONG tscCalQpc           = tscCalQ.QuadPart;
    const unsigned long long tscCalTsc = __rdtsc();
    double tscPerQpc                   = 0.0;   // (0 = not measured yet: QPC)

    LARGE_INTEGER lq[8]{};
    const auto lus =[&](int a, int b) { return (double)(lq[b].QuadPart - lq[a].QuadPart) * 1e6 / (double)freq.QuadPart; };

    while (!renderView->windowShouldClose())
    {
        if (loopLog)
        {
            for (auto& q : lq)
                q.QuadPart = 0;
            QueryPerformanceCounter(&lq[0]);
            lq[1] = lq[2] = lq[0];
        }
        // OpenDash just-in-time vsync pacing (see jitEnabled): wait for this frame's start, just before its vblank
        const bool jitWanted = jitEnabled && getContextAttrs().vsync && !forceTimer && vblankOutput;
        if (jitWanted != jitWas)
        {
            jitWas       = jitWanted;
            divDoneFor   = 0;
            divDrawStart = 0.0;
            divTargetVb  = 0.0;
            divLate      = 0;
            divSkipNext  = false;
        }
        if (const bool on = jitWanted || divideWas; on != clockOn)
        {
            clockOn = on;
            vclock.enable(on && vblankOutput);
        }
        bool jit = false;
        if (jitWanted)
        {
            const double qf = (double)freq.QuadPart;
            for (int guard = 0; guard < 64; guard++)
            {
                const VblankClock::Snap vb = vclock.get();
                LARGE_INTEGER t;
                QueryPerformanceCounter(&t);
                const double period  = vb.period / qf;
                const double sinceVb = (double)(t.QuadPart - vb.last) / qf;
                if (!vb.last || period <= 0.0 || sinceVb < 0.0 || sinceVb > 8.0 * period)
                    break;   // (no vblank clock yet: the pacing below)
                measureDrawn(period);
                long long k  = (long long)std::floor(sinceVb / period) + 1;   // the next vblank: k periods on
                uint64_t idx = vb.count + (uint64_t)k;
                if (idx <= divDoneFor)
                {
                    k += (long long)(divDoneFor + 1 - idx);
                    idx = divDoneFor + 1;
                }
                const double lead      = std::min(divCost + g_axGpuFrameSec + divMargin, 0.95 * period);
                const double untilDraw = (double)k * period - sinceVb - lead;
                if (untilDraw > 0.0)
                {
                    sleepFor(untilDraw);
                    continue;   // (looked at again: the clock may have seen a vblank meanwhile)
                }
                divDoneFor = idx;
                if (divSkipNext)
                {
                    divSkipNext = false;
                    continue;
                }
                if (divLate < 3 && !director->pollFrameLatency())
                {
                    divLate++;
                    divClean  = 0;
                    divMargin = std::min(divMargin + 0.0005, 0.9 * period);
                    continue;
                }
                if (divLate >= 3)
                    director->waitFrameLatency();   // (the display is not taking frames - minimized: bounded wait)
                divLate = 0;
                if (++divClean >= 600)
                {
                    divClean  = 0;
                    divMargin = std::max(0.0005, divMargin - 0.00005);
                }
                const double nowS = steadySec();
                divDrawStart      = nowS;
                divTargetVb       = nowS + ((double)k * period - sinceVb);
                jit               = true;
                break;
            }
        }
        // OpenDash: with vertical sync, the frame-latency wait (the previous frame on screen) comes before the frame
        // time is taken: the loop runs one frame per refresh, aligned to it, and the input is polled right after
        if (getContextAttrs().vsync && !forceTimer && !jit)
        {
            // (a frame that does not fit in a refresh would turn every wait into a missed refresh - half the frame
            // rate: those frames are paced by the swapchain alone)
            if (vblankOutput && (!g_axFrameLatencyFeedback || vblankForce))
            {
                LARGE_INTEGER t;
                QueryPerformanceCounter(&t);
                const auto sec = [&](LONGLONG d) { return (double)d / (double)freq.QuadPart; };
                if (!vblankSkipping)
                {
                    if (vblankDone.QuadPart)
                    {
                        const double work = sec(t.QuadPart - vblankDone.QuadPart);
                        latprobe::record('K', latprobe::g_frame.load(), work, g_axGpuFrameSec);
                        // (the frame and its GPU work must both fit: the GPU starts each frame only when it is drawn,
                        // right after the vblank - Intel's iGPU on Dash is GPU-bound with a 0.7 ms CPU frame)
                        const bool heavy = work > 0.75 * refreshSec || work + g_axGpuFrameSec > 0.8 * refreshSec;
                        heavyFrames      = heavy ? heavyFrames + 1 : std::max(0, heavyFrames - 1);
                        // (a hitch - start-up, a level load, a scene change: the frames around it left a frame queued
                        // for good on Intel graphics, 1 refresh more latency; draining now hides in the hitch)
                        if (work > 3.0 * refreshSec)
                            drain = true;
                    }
                    if (heavyFrames >= 8)
                    {
                        // (a quick relapse doubles the next stretch: a level heavy all along is not probed every 2 s)
                        skipFor        = waitedFrames < 60 ? std::min(skipFor * 2, 8000) : 120;
                        vblankSkipping = true;
                        latprobe::record('V', latprobe::g_frame.load(), latprobe::on() ? latprobe::now() : 0.0, 1.0);
                        skipLeft       = skipFor;
                        skipCpu        = 0.0;
                    }
                }
                else if (loopPrev.QuadPart)
                    skipCpu += 0.1 * (sec(t.QuadPart - loopPrev.QuadPart) - latencyWaitSec + g_axGpuFrameSec - skipCpu);
                if (vblankSkipping && --skipLeft <= 0 && skipCpu < 0.6 * refreshSec)
                {
                    vblankSkipping = false;
                    latprobe::record('V', latprobe::g_frame.load(), latprobe::on() ? latprobe::now() : 0.0, 0.0);
                    heavyFrames    = 0;
                    waitedFrames   = 0;
                    drain          = true;   // (the queue the skipping built)
                }
                // (the Intel driver releases the swapchain images early: a GPU hitch - a texture's first use - can leave
                // a frame in its queue for good with no sign of it on the CPU; the game drains at quiet moments)
                if (g_axLatencyDrainRequest)
                {
                    g_axLatencyDrainRequest = false;
                    drain                   = true;
                }
                if (drain && !vblankSkipping)
                {
                    drain = false;
                    for (int i = 0; i < 4; i++)   // (Intel holds ~3 frames)
                        vblankOutput->WaitForVBlank();
                }
                vblankDone.QuadPart = 0;
                if (!vblankSkipping)
                {
                    vblankOutput->WaitForVBlank();
                    QueryPerformanceCounter(&vblankDone);
                    waitedFrames++;
                }
                loopPrev = t;
            }
            // AX_TEST_HEAVY=<from>:<to>:<ms> (tests): frames from..to take that much longer (the skip / drain path)
            static int heavyFrom = -1, heavyTo = -1;
            static double heavyMs = 0.0;
            if (heavyFrom == -1)
            {
                heavyFrom = 0;
                if (const char* h = std::getenv("AX_TEST_HEAVY"))
                    std::sscanf(h, "%d:%d:%lf", &heavyFrom, &heavyTo, &heavyMs);
            }
            if (heavyMs > 0.0)
            {
                const auto f = (int)latprobe::g_frame.load();
                if (f >= heavyFrom && f <= heavyTo)
                {
                    LARGE_INTEGER h0, h1;
                    QueryPerformanceCounter(&h0);
                    do
                        QueryPerformanceCounter(&h1);
                    while ((double)(h1.QuadPart - h0.QuadPart) * 1000.0 / (double)freq.QuadPart < heavyMs);
                }
            }
            LARGE_INTEGER w0, w1;
            QueryPerformanceCounter(&w0);
            director->waitFrameLatency();
            QueryPerformanceCounter(&w1);
            latencyWaitSec = (double)(w1.QuadPart - w0.QuadPart) / (double)freq.QuadPart;
            lq[1] = w0;
            lq[2] = w1;
        }
        QueryPerformanceCounter(&nNow);

        director->performFrameBoundaryTasks();
        if (loopLog)
            QueryPerformanceCounter(&lq[3]);

        const bool vsync = getContextAttrs().vsync;
        if (vsync != vsyncWas)
        {
            vsyncWas = vsync;
            updateRefresh();
        }
        const LONGLONG target = !vsync ? _animationInterval.QuadPart : forceTimer ? refreshQpc : 0;

        interval = nNow.QuadPart - nLast.QuadPart;

        // OpenDash Draw Divide: is it in effect, and is this pass the one that draws (see vclock above)
        const bool divide = g_axDrawDivide && !vsync && refreshQpc > 0 && (double)target < 0.95 * (double)refreshQpc;
        if (divide != divideWas)
        {
            divideWas            = divide;
            g_axDrawDivideActive = divide;   // (the next drawn frame recreates the swapchain: FIFO while it is on)
            // (the vblank clock follows divideWas at the next loop's top)
            divDoneFor   = 0;
            divAccum     = 0.0;
            divDrawStart = 0.0;
            divLate      = 0;
        }
        bool divDraw         = true;
        LONGLONG divWakeLeft = -1;   // QPC ticks to the next pass that would draw (-1 = none known)
        if (divide)
        {
            divDraw          = false;
            const double now = steadySec();
            measureDrawn((double)refreshQpc / (double)freq.QuadPart);   // (the drawn frame's present has returned meanwhile)
            VblankClock::Snap vb = vblankOutput ? vclock.get() : VblankClock::Snap{};
            // (a vblank seen after nNow was taken: use the clock as it was then, one vblank back; else the time since is
            // negative and the pass falls to the no-clock rule, drawing a second frame for one vblank)
            if (vb.last > nNow.QuadPart && vb.count > 0 && vb.period > 0.0 && (double)(vb.last - nNow.QuadPart) < vb.period)
            {
                vb.last -= (LONGLONG)vb.period;
                vb.count--;
            }
            const double qpcSec        = (double)freq.QuadPart;
            const double period        = vb.period / qpcSec;
            const double sinceVb       = (double)(nNow.QuadPart - vb.last) / qpcSec;
            if (vb.last && period > 0.0 && sinceVb >= 0.0 && sinceVb < 8.0 * period)
            {
                const long long k  = (long long)std::floor(sinceVb / period) + 1;   // the next vblank: k periods on
                const uint64_t idx = vb.count + (uint64_t)k;
                const double lead  = std::min(divCost + g_axGpuFrameSec + divMargin, 0.95 * period);
                const double untilDraw = (double)k * period - sinceVb - lead;   // s from now to that frame's start
                if (idx != divDoneFor && untilDraw <= 0.0)
                {
                    divDoneFor = idx;
                    // (the previous frame still waiting for the display: it was late - this vblank shows it)
                    if (divLate < 3 && !director->pollFrameLatency())
                    {
                        divLate++;
                        divClean  = 0;
                        divMargin = std::min(divMargin + 0.0005, 0.9 * period);
                    }
                    else
                    {
                        divDraw = true;
                        divLate = 0;
                        if (++divClean >= 600)
                        {
                            divClean  = 0;
                            divMargin = std::max(0.0005, divMargin - 0.00005);
                        }
                    }
                }
                // (the next frame due: this vblank's, or the one after it)
                const double nextDraw = idx != divDoneFor ? untilDraw : untilDraw + period;
                divWakeLeft = (LONGLONG)(std::max(0.0, nextDraw) * qpcSec);
            }
            else if (interval >= target)
            {
                // no vblank clock: draw-divide's rule (a frame each time the summed delta reaches one refresh)
                divAccum += (double)interval / qpcSec;
                const double r = (double)refreshQpc / qpcSec;
                if (divAccum >= r)
                {
                    divAccum = std::min(divAccum - r, r);
                    divDraw  = true;
                }
            }
            if (divDraw)
                divDrawStart = now;
            // AX_DIVIDE_LOG=<file> (probe): per drawn frame the time (ms), the vblank it is for, the time to that vblank,
            // the lead and its parts (ms), the vblanks skipped before it
            static FILE* divLog = [] { const char* p = std::getenv("AX_DIVIDE_LOG"); return p ? std::fopen(p, "w") : nullptr; }();
            if (divLog && divDraw)
            {
                const double period = vb.period / (double)freq.QuadPart;
                const double sinceVb = (double)(nNow.QuadPart - vb.last) / (double)freq.QuadPart;
                const double toVb    = vb.last && period > 0.0 ? (std::floor(sinceVb / period) + 1.0) * period - sinceVb : -1.0;
                std::fprintf(divLog, "%.3f vb %llu to %.3f cost %.3f gpu %.3f margin %.3f period %.4f late %d clock %d\n", now * 1e3,
                             (unsigned long long)divDoneFor, toVb * 1e3, divCost * 1e3, g_axGpuFrameSec * 1e3, divMargin * 1e3,
                             period * 1e3, divLate, vb.last ? 1 : 0);
                static unsigned n = 0;
                if (++n % 240 == 0)
                    std::fflush(divLog);
            }
        }
        g_axFrameWillDraw = divDraw;

        if (interval >= target || (divide && divDraw))
        {
            nLast.QuadPart = nNow.QuadPart;
            if (vsync && !forceTimer)
            {
                // (the 0.5 s frame-rate check; also follows the window to another monitor - checkMonitorChanged)
                fpsFrames++;
                fpsTime += (double)interval / (double)freq.QuadPart;
                if (fpsTime > 0.5)
                {
                    const double fps = fpsFrames / fpsTime;
                    HWND hwnd        = static_cast<HWND>(renderView->getNativeWindow());
                    if (hwnd && MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) != monitor)
                        updateRefresh();
                    else
                    {
                        fpsFrames = 0;
                        fpsTime   = 0.0;
                        if (fps > 1.2 / refreshSec)
                            forceTimer = true;
                    }
                }
            }
            // The frame delta (GD computes it here, Smooth Fix included): with vsync whole refreshes, remainder carried
            // (raw deltas follow uneven image releases: 2 steps then 0); else the measured time, snapped within 10%.
            double dt = (double)interval / (double)freq.QuadPart;
            if (vsync && !forceTimer)
            {
                // a phase-locked refresh period (a = 0.02) that pulls the carried remainder to 0, keeping it away from the
                // half-refresh rounding edge; DWM's reported rate can differ from the real flip rate (239.5 vs 240.1 Hz).
                const double raw   = dt;
                const double total = raw + vsyncCarry;
                const long long n  = std::max(0LL, std::llround(total / vsyncPeriod));
                dt                 = (double)n * vsyncPeriod;
                vsyncCarry         = total - dt;
                if (n >= 1 && raw > 0.5 * n * vsyncPeriod && raw < 1.5 * n * vsyncPeriod)
                    vsyncPeriod += 0.02 * (raw / (double)n - vsyncPeriod);
                vsyncPeriod += 0.0001 * vsyncCarry;
                vsyncPeriod = std::clamp(vsyncPeriod, 0.5 * refreshSec, 2.0 * refreshSec);
            }
            else
            {
                const double ref = vsync ? refreshSec : (double)_animationInterval.QuadPart / (double)freq.QuadPart;
                if (g_axSmoothFix && std::fabs(dt - ref) <= ref * 0.1)
                    dt = ref;
            }
            if (loopLog)
                QueryPerformanceCounter(&lq[4]);
            director->renderFrame(static_cast<float>(dt));
            if (loopLog)
                QueryPerformanceCounter(&lq[5]);
            bool idleInputWaits = false;
            if (g_axLoopSkipped)
            {
                // OpenDash Draw Divide, a skipped loop: loops until the next draw / step (g_axLoopIdleSec) run here, ending
                // when input waits. GetInputState every loop, GetQueueStatus (win32k) every 10 us; clock = invariant TSC else QPC.
                static const bool everyClock = [] { const char* e = std::getenv("AX_IDLE_EVERYCLOCK"); return e && e[0] == '1'; }();
                const bool idleMenu      = g_axLoopIdleSkipped;
                bool inputWaits          = false;   // (ended for input: an idle menu polls it now, not 0.1 ms on)
                const LONGLONG capTicks  = idleMenu ? freq.QuadPart / 10000 : freq.QuadPart / 1000;
                LONGLONG span            = std::min(capTicks, (LONGLONG)(std::max(0.0, g_axLoopIdleSec) * (double)freq.QuadPart));
                if (divide && divWakeLeft >= 0)
                    span = std::min(span, divWakeLeft);
                const LONGLONG until     = nNow.QuadPart + span;
                const LONGLONG fullEvery = std::max<LONGLONG>(1, freq.QuadPart / 100000);   // 10 us
                unsigned n               = 0;
                LARGE_INTEGER t;
                QueryPerformanceCounter(&t);
                const unsigned long long c0 = __rdtsc();
                if (tscUsable && t.QuadPart - tscCalQpc >= freq.QuadPart / 4)
                    tscPerQpc = (double)(c0 - tscCalTsc) / (double)(t.QuadPart - tscCalQpc);
                if (tscPerQpc > 0.0)
                {
                    const auto toTsc = [&](LONGLONG q) { return (unsigned long long)((double)std::max<LONGLONG>(0, q) * tscPerQpc); };
                    const unsigned long long untilC  = c0 + toTsc(until - t.QuadPart);
                    const unsigned long long targetC = toTsc(target);
                    const unsigned long long fullC   = toTsc(fullEvery);
                    unsigned long long lastC         = c0 - std::min(c0, toTsc(t.QuadPart - nNow.QuadPart));
                    unsigned long long nextFullC     = c0;
                    if (targetC == 0 && !everyClock)
                    {
                        for (;;)
                        {
                            const unsigned long long c = __rdtsc();
                            if (c >= untilC)
                                break;
                            if (!idleMenu && c >= nextFullC)
                            {
                                if (GetQueueStatus(QS_ALLINPUT) != 0)
                                    break;
                                nextFullC = c + fullC;
                            }
                            unsigned i = 0;
                            while (i < 16 && !GetInputState())
                                i++;
                            n += i;
                            if (i < 16)
                            {
                                inputWaits = true;
                                break;
                            }
                        }
                    }
                    else
                    {
                        for (;;)
                        {
                            const unsigned long long c = __rdtsc();
                            if (c >= untilC)
                                break;
                            if (GetInputState())
                            {
                                inputWaits = true;
                                break;
                            }
                            if (!idleMenu && c >= nextFullC)
                            {
                                if (GetQueueStatus(QS_ALLINPUT) != 0)
                                    break;
                                nextFullC = c + fullC;
                            }
                            if (c - lastC >= targetC)
                            {
                                lastC = c;
                                n++;
                            }
                        }
                    }
                }
                else
                {
                    LONGLONG lastLoop = nNow.QuadPart;
                    LONGLONG nextFull = nNow.QuadPart;
                    for (;;)
                    {
                        QueryPerformanceCounter(&t);
                        if (t.QuadPart >= until)
                            break;
                        if (GetInputState())
                        {
                            inputWaits = true;
                            break;
                        }
                        if (!idleMenu && t.QuadPart >= nextFull)
                        {
                            if (GetQueueStatus(QS_ALLINPUT) != 0)
                                break;
                            nextFull = t.QuadPart + fullEvery;
                        }
                        if (t.QuadPart - lastLoop >= target)
                        {
                            lastLoop = t.QuadPart;
                            n++;
                        }
                    }
                }
                g_axLoopsSinceDraw += n;
                g_axRateLoops += n;
                idleInputWaits = inputWaits;
            }
            // (Director.cpp: an idle menu loop polls sparsely, in drawScene - but input waiting is read now)
            if (!g_axLoopIdleSkipped || idleInputWaits)
                renderView->pollEvents();
            if (loopLog)
            {
                QueryPerformanceCounter(&lq[6]);
                // (+ the drawn frame's phases, us: begin frame, visit, renderer, end frame - Director's PhaseMs)
                static double phPrev[4] = {};
                double ph[4];
                for (int i = 0; i < 4; i++)
                {
                    ph[i]     = (g_axPhaseMs[i] - phPrev[i]) * 1e3;
                    phPrev[i] = g_axPhaseMs[i];
                }
                std::fprintf(loopLog, "%.3f vb %.0f wait %.0f bound %.0f check %.0f render %.0f poll %.0f dt %.3f draw %d skip %d ph %.0f %.0f %.0f %.0f\n",
                             (double)lq[0].QuadPart * 1e3 / (double)freq.QuadPart, lus(0, 1), lus(1, 2), lus(2, 3), lus(3, 4),
                             lus(4, 5), lus(5, 6), dt * 1e3, g_axFrameWillDraw ? 1 : 0, g_axLoopSkipped ? 1 : 0, ph[0], ph[1], ph[2], ph[3]);
                static unsigned lines = 0;
                if (++lines % 240 == 0)
                    std::fflush(loopLog);
            }
        }
        else
        {
            LONGLONG left = target - interval;
            if (divide && divWakeLeft >= 0)
                left = std::min(left, divWakeLeft);   // (Draw Divide: wake for the frame due before the vblank)
            const LONGLONG spin = freq.QuadPart * 6 / 10000;   // 0.6 ms
            if (left > spin && waitTimer)
            {
                LARGE_INTEGER due;
                due.QuadPart = -(LONGLONG)((double)(left - spin) * 1e7 / (double)freq.QuadPart);   // relative, 100 ns
                if (SetWaitableTimer(waitTimer, &due, 0, nullptr, nullptr, FALSE))
                    WaitForSingleObject(waitTimer, INFINITE);
            }
            else if (left > spin)
                Sleep(1);
            else
                YieldProcessor();
        }
    }
    if (waitTimer)
        CloseHandle(waitTimer);
    if (vblankOutput)
        vblankOutput->Release();

    // Director should still do a cleanup if the window was closed manually.
    if (renderView->isGfxContextReady())
    {
        director->end();
        director->renderFrame();
        director = nullptr;
    }
    renderView->release();

    return 0;
}

void Application::setAnimationInterval(float interval)
{
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    _animationInterval.QuadPart = (LONGLONG)(interval * freq.QuadPart);
}

LanguageType Application::getCurrentLanguage()
{
    LanguageType ret = LanguageType::ENGLISH;

    LCID localeID = GetUserDefaultLCID();

    unsigned short primaryLanguageID = PRIMARYLANGID(localeID);
    unsigned short subLanguageID     = SUBLANGID(localeID);

    switch (primaryLanguageID)
    {
    case LANG_CHINESE:
        switch (subLanguageID)
        {
        case SUBLANG_CHINESE_SIMPLIFIED:
            ret = LanguageType::CHINESE;
            break;
        case SUBLANG_CHINESE_TRADITIONAL:
            ret = LanguageType::CHINESE_TRADITIONAL;
            break;
        default:
            ret = LanguageType::CHINESE;
            break;
        }
        break;
    case LANG_ENGLISH:
        ret = LanguageType::ENGLISH;
        break;
    case LANG_FRENCH:
        ret = LanguageType::FRENCH;
        break;
    case LANG_ITALIAN:
        ret = LanguageType::ITALIAN;
        break;
    case LANG_GERMAN:
        ret = LanguageType::GERMAN;
        break;
    case LANG_SPANISH:
        ret = LanguageType::SPANISH;
        break;
    case LANG_DUTCH:
        ret = LanguageType::DUTCH;
        break;
    case LANG_RUSSIAN:
        ret = LanguageType::RUSSIAN;
        break;
    case LANG_KOREAN:
        ret = LanguageType::KOREAN;
        break;
    case LANG_JAPANESE:
        ret = LanguageType::JAPANESE;
        break;
    case LANG_HUNGARIAN:
        ret = LanguageType::HUNGARIAN;
        break;
    case LANG_PORTUGUESE:
        ret = LanguageType::PORTUGUESE;
        break;
    case LANG_ARABIC:
        ret = LanguageType::ARABIC;
        break;
    case LANG_NORWEGIAN:
        ret = LanguageType::NORWEGIAN;
        break;
    case LANG_POLISH:
        ret = LanguageType::POLISH;
        break;
    case LANG_TURKISH:
        ret = LanguageType::TURKISH;
        break;
    case LANG_UKRAINIAN:
        ret = LanguageType::UKRAINIAN;
        break;
    case LANG_ROMANIAN:
        ret = LanguageType::ROMANIAN;
        break;
    case LANG_BULGARIAN:
        ret = LanguageType::BULGARIAN;
        break;
    case LANG_BELARUSIAN:
        ret = LanguageType::BELARUSIAN;
        break;
    }

    return ret;
}

const char* Application::getCurrentLanguageCode()
{
    LANGID lid           = GetUserDefaultUILanguage();
    const LCID locale_id = MAKELCID(lid, SORT_DEFAULT);
    static char code[3]  = {0};
    GetLocaleInfoA(locale_id, LOCALE_SISO639LANGNAME, code, sizeof(code));
    code[2] = '\0';
    return code;
}

Application::Platform Application::getTargetPlatform()
{
    return Platform::Win32;
}

std::string Application::getVersion()
{
    std::string_view version = ""sv;
    char buf[128];
    TCHAR szVersionFile[MAX_PATH];
    GetModuleFileName(NULL, szVersionFile, MAX_PATH);
    DWORD verHandle = NULL;
    UINT size       = 0;
    LPBYTE lpBuffer = NULL;
    DWORD verSize   = GetFileVersionInfoSize(szVersionFile, &verHandle);

    if (verSize != NULL)
    {
        LPSTR verData = new char[verSize];

        if (GetFileVersionInfo(szVersionFile, verHandle, verSize, verData))
        {
            if (VerQueryValue(verData, L"\\", (VOID FAR * FAR*)&lpBuffer, &size))
            {
                if (size)
                {
                    VS_FIXEDFILEINFO* verInfo = (VS_FIXEDFILEINFO*)lpBuffer;
                    if (verInfo->dwSignature == 0xfeef04bd)
                    {

                        // Doesn't matter if you are on 32 bit or 64 bit,
                        // DWORD is always 32 bits, so first two revision numbers
                        // come from dwFileVersionMS, last two come from dwFileVersionLS
                        version = fmt::format_to_z(buf, "{}.{}.{}.{}", (verInfo->dwFileVersionMS >> 16) & 0xffff,
                                                   (verInfo->dwFileVersionMS >> 0) & 0xffff,
                                                   (verInfo->dwFileVersionLS >> 16) & 0xffff,
                                                   (verInfo->dwFileVersionLS >> 0) & 0xffff);
                    }
                }
            }
        }
        delete[] verData;
    }
    return std::string{version};
}

bool Application::openURL(std::string_view url)
{
    std::wstring wURL = ntcvt::from_chars(url, CP_UTF8);
    HINSTANCE r       = ShellExecuteW(NULL, L"open", wURL.c_str(), NULL, NULL, SW_SHOWNORMAL);
    return (size_t)r > 32;
}

}  // namespace ax

//////////////////////////////////////////////////////////////////////////
// Local function
//////////////////////////////////////////////////////////////////////////
static void PVRFrameEnableControlWindow(bool bEnable)
{
    HKEY hKey = 0;

    // Open PVRFrame control key, if not exist create it.
    if (ERROR_SUCCESS != RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Imagination Technologies\\PVRVFRame\\STARTUP\\",
                                         0, 0, REG_OPTION_NON_VOLATILE, KEY_ALL_ACCESS, 0, &hKey, nullptr))
    {
        return;
    }

    const WCHAR* wszValue = L"hide_gui";
    const auto svNewData  = (bEnable) ? L"NO"sv : L"YES"sv;
    WCHAR wszOldData[256] = {0};
    DWORD dwSize          = static_cast<DWORD>(sizeof(wszOldData));
    LSTATUS status        = RegQueryValueExW(hKey, wszValue, 0, nullptr, (LPBYTE)wszOldData, &dwSize);
    if (ERROR_FILE_NOT_FOUND == status    // the key not exist
        || (ERROR_SUCCESS == status       // or the hide_gui value is exist
            && svNewData != wszOldData))  // but new data and old data not equal
    {
        dwSize = static_cast<DWORD>(sizeof(WCHAR) * (svNewData.length() + 1));
        RegSetValueEx(hKey, wszValue, 0, REG_SZ, (const BYTE*)svNewData.data(), dwSize);
    }

    RegCloseKey(hKey);
}
