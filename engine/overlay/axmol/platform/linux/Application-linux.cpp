/****************************************************************************
Copyright (c) 2011      Laschweinski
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
#include "axmol/platform/linux/Application-linux.h"
#include <unistd.h>
#include <sys/time.h>
#include <string>
#include <thread>
#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/platform/FileUtils.h"
#include "GLFW/glfw3.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ax
{

Application::Application() : _animationInterval(16666667)
{
    AX_ASSERT(!s_axmolApp);
    s_axmolApp = this;
}

Application::~Application()
{
    AX_ASSERT(this == s_axmolApp);
    s_axmolApp = nullptr;
}

// OpenDash: Director.cpp state the loop below reads / sets (see the Win32 loop, Application-win32.cpp)
extern bool g_axDrawDivide;          // (OpenDash option 9005)
extern bool g_axDrawDivideActive;    // (in effect - set here)
extern bool g_axFrameWillDraw;       // (this loop draws - set here before renderFrame)
extern bool g_axLoopIdleSkipped;
extern bool g_axSmoothFix;
extern std::atomic<double> g_axPresentDoneSec;   // (the last present call's return, steady clock s)
extern std::atomic<double> g_axDisplayedSec;     // (the last present-wait id seen on screen, steady clock s)
extern std::atomic<uint64_t> g_axDisplayedCount;
extern double g_axPhaseMs[4];
extern bool g_axPhaseTiming;

int Application::run()
{
    initContextAttrs();
    // Initialize instance and axmol.
    if (!applicationDidFinishLaunching())
    {
        return 0;
    }

    auto director   = Director::getInstance();
    auto renderView = director->getRenderView();

    // Retain renderView to avoid renderView being released in the while loop
    renderView->retain();

    // OpenDash: the frame pacing of the Win32 loop (GD's CCApplication::run, PC libcocos2d 0x75e30) minus its DXGI parts:
    // vsync on waits for the frame latency before taking the frame time, off uses the interval, Draw Divide draws per vblank.
    using clk            = std::chrono::steady_clock;
    const auto steadySec = [] { return std::chrono::duration<double>(clk::now().time_since_epoch()).count(); };
    const auto sleepFor  = [&](double sec) {
        const double until  = steadySec() + sec;
        const double coarse = sec - 0.0003;
        if (coarse > 0.0)
            std::this_thread::sleep_for(std::chrono::duration<double>(coarse));
        while (steadySec() < until)
        {
#if defined(__x86_64__) || defined(__i386__)
            __builtin_ia32_pause();
#endif
        }
    };

    bool vsyncWas      = !getContextAttrs().vsync;
    double refreshSec  = 1.0 / 60.0;
    double vsyncPeriod = refreshSec;
    double vsyncCarry  = 0.0;
    bool forceTimer    = false;
    int fpsFrames      = 0;
    double fpsTime     = 0.0;
    const auto updateRefresh = [&] {
        int hz = 0;
        if (GLFWmonitor* m = glfwGetPrimaryMonitor())
            if (const GLFWvidmode* mode = glfwGetVideoMode(m))
                hz = mode->refreshRate;
        refreshSec  = 1.0 / (double)(hz > 1 ? hz : 60);
        vsyncPeriod = refreshSec;
        vsyncCarry  = 0.0;
        forceTimer  = false;
        fpsFrames   = 0;
        fpsTime     = 0.0;
    };

    // the vblank clock (Draw Divide): a vblank's time and the period, locked to the frames' on-screen times
    double vbBase       = 0.0;
    double vbPeriod     = 0.0;
    uint64_t vbSeen     = 0;
    double divCost      = 0.002;   // s: a drawn loop's start to its present returning
    double divMargin    = 0.0015;  // s (the compositor composites before the vblank)
    int divClean        = 0;
    int divLate         = 0;       // vblanks skipped in a row (the display is not taking frames: minimized)
    double divDoneFor   = 0.0;     // the vblank the newest drawn (or skipped) frame was for
    double divDrawStart = 0.0;     // the last drawn loop's start (0 = its present already measured)
    double divTargetVb  = 0.0;     // the vblank the last drawn frame was for (0 = its on-screen time already seen)
    double divAccum     = 0.0;     // (no clock) the summed delta since the last drawn frame
    bool divideWas      = false;
    const auto clockUpdate = [&] {
        const uint64_t n = g_axDisplayedCount.load(std::memory_order_acquire);
        if (n == vbSeen)
            return;
        vbSeen         = n;
        const double t = g_axDisplayedSec.load(std::memory_order_relaxed);
        if (vbPeriod <= 0.0)
            vbPeriod = refreshSec;
        if (vbBase <= 0.0 || t - vbBase > 8.0 * vbPeriod || t < vbBase)
            vbBase = t;
        else
        {
            const double k = std::max(1.0, std::round((t - vbBase) / vbPeriod));
            const double pred = vbBase + k * vbPeriod;
            const double err  = t - pred;
            if (std::fabs(err) < 0.35 * vbPeriod)
            {
                vbBase = pred + 0.2 * err;
                vbPeriod += 0.02 * err / k;
                vbPeriod = std::clamp(vbPeriod, 0.9 * refreshSec, 1.1 * refreshSec);
            }
            else
                vbBase = t;
        }
        // the drawn frame this time is for: late = a refresh after the vblank it was drawn for
        if (divTargetVb > 0.0)
        {
            if (t > divTargetVb + 0.5 * vbPeriod)
            {
                divMargin = std::min(divMargin + 0.0005, 0.9 * vbPeriod);
                divClean  = 0;
            }
            else if (++divClean >= 600)
            {
                divClean  = 0;
                divMargin = std::max(0.0005, divMargin - 0.00005);
            }
            divTargetVb = 0.0;
        }
    };
    const auto measureDrawn = [&] {
        const double pd = g_axPresentDoneSec.load(std::memory_order_relaxed);
        if (divDrawStart <= 0.0 || pd <= divDrawStart)
            return;
        const double c = pd - divDrawStart;   // (a frame longer than a refresh is a hitch, not what the next costs)
        if (c < refreshSec)
            divCost += (c > divCost ? 0.25 : 0.02) * (c - divCost);
        divDrawStart = 0.0;
    };

    // AX_LOOPLOG=<file> (stutter probe): every loop pass that took over AX_LOOPLOG_MS (default 0 = every updated one):
    // its time (ms), the frame-latency wait, renderFrame and pollEvents (us), the delta, drawn, + drawScene's phases (us)
    static FILE* loopLog = [] { const char* p = std::getenv("AX_LOOPLOG"); return p ? std::fopen(p, "w") : nullptr; }();
    const double loopLogMs = [] { const char* e = std::getenv("AX_LOOPLOG_MS"); return e ? std::atof(e) : 0.0; }();
    if (loopLog)
        g_axPhaseTiming = true;

    double last = steadySec();
    while (!renderView->windowShouldClose())
    {
        const double t0 = steadySec();
        director->performFrameBoundaryTasks();

        const bool vsync = getContextAttrs().vsync;
        if (vsync != vsyncWas)
        {
            vsyncWas = vsync;
            updateRefresh();
        }
        const double interval = (double)_animationInterval.count() * 1e-9;

        // Draw Divide: in effect?
        const bool divide = g_axDrawDivide && !vsync && interval < 0.95 * refreshSec;
        if (divide != divideWas)
        {
            divideWas            = divide;
            g_axDrawDivideActive = divide;   // (the next drawn frame recreates the swapchain: FIFO while it is on)
            divDoneFor = divDrawStart = divTargetVb = divAccum = 0.0;
            divLate    = 0;
        }

        double tw = t0, dt = 0.0;
        bool run = true, divDraw = true;
        double wake = -1.0;   // s from now to the next pass that would draw (Draw Divide; -1 = none known)
        if (vsync && !forceTimer)
        {
            // the previous frame on screen first, then the frame time
            director->waitFrameLatency();
            tw              = steadySec();
            const double raw = tw - last;
            last             = tw;
            // whole refreshes, the remainder carried; a phase-locked period (follows the frame intervals, pulls the
            // remainder to 0) - see the Win32 loop
            const double total = raw + vsyncCarry;
            const long long n  = std::max(0LL, std::llround(total / vsyncPeriod));
            dt                 = (double)n * vsyncPeriod;
            vsyncCarry         = total - dt;
            if (n >= 1 && raw > 0.5 * n * vsyncPeriod && raw < 1.5 * n * vsyncPeriod)
                vsyncPeriod += 0.02 * (raw / (double)n - vsyncPeriod);
            vsyncPeriod += 0.0001 * vsyncCarry;
            vsyncPeriod = std::clamp(vsyncPeriod, 0.5 * refreshSec, 2.0 * refreshSec);
            // (GD: frames faster than 1.2 x the refresh rate = the swap does not pace - a timer at the refresh interval)
            fpsFrames++;
            fpsTime += raw;
            if (fpsTime > 0.5)
            {
                if (fpsFrames / fpsTime > 1.2 / refreshSec)
                    forceTimer = true;
                fpsFrames = 0;
                fpsTime   = 0.0;
            }
        }
        else
        {
            const double target = vsync ? refreshSec : interval;
            const double now    = t0;
            const double since  = now - last;
            if (divide)
            {
                divDraw = false;
                measureDrawn();
                clockUpdate();
                const double period = vbPeriod > 0.0 ? vbPeriod : refreshSec;
                const double sinceVb = now - vbBase;
                const double lead    = std::min(divCost + divMargin, 0.95 * period);
                if (vbBase > 0.0 && sinceVb >= 0.0 && sinceVb < 8.0 * period)
                {
                    double vb = vbBase + (std::floor(sinceVb / period) + 1.0) * period;   // the next vblank
                    while (vb <= divDoneFor + 0.5 * period)
                        vb += period;
                    const double untilDraw = vb - now - lead;
                    if (untilDraw <= 0.0)
                    {
                        divDoneFor = vb;
                        // (the previous frame still waiting for the display: it was late - this vblank shows it)
                        if (divLate < 3 && !director->pollFrameLatency())
                        {
                            divLate++;
                            divClean  = 0;
                            divMargin = std::min(divMargin + 0.0005, 0.9 * period);
                        }
                        else
                        {
                            divDraw     = true;
                            divLate     = 0;
                            divTargetVb = vb;
                        }
                        wake = std::max(0.0, untilDraw + period);
                    }
                    else
                        wake = untilDraw;
                }
                else
                {
                    // no vblank clock (yet): a frame each time the summed delta reaches one refresh and the last is shown
                    if (divAccum + since >= period && director->pollFrameLatency())
                        divDraw = true;
                }
                if (divDraw)
                    divDrawStart = now;
            }
            run = since >= target || (divide && divDraw);
            if (run)
            {
                last = now;
                dt   = since;
                if (divide)
                    divAccum = divDraw ? 0.0 : std::min(divAccum + since, refreshSec);
                if (g_axSmoothFix && std::fabs(dt - target) <= target * 0.1)
                    dt = target;
            }
            else
            {
                double left = target - since;
                if (wake >= 0.0)
                    left = std::min(left, wake);
                if (left > 0.0)
                    sleepFor(left);
            }
        }

        if (run)
        {
            g_axFrameWillDraw = divDraw;
            const double tr = steadySec();
            director->renderFrame(static_cast<float>(dt));
            const double tp = steadySec();
            // (Director.cpp: an idle menu loop polls sparsely, in drawScene)
            if (!g_axLoopIdleSkipped)
                renderView->pollEvents();
            if (loopLog)
            {
                const double te = steadySec();
                static double phPrev[4] = {};
                double ph[4];
                for (int i = 0; i < 4; i++)
                {
                    ph[i]     = (g_axPhaseMs[i] - phPrev[i]) * 1e3;
                    phPrev[i] = g_axPhaseMs[i];
                }
                if ((te - t0) * 1e3 >= loopLogMs)
                {
                    std::fprintf(loopLog, "%.3f pass %.0f wait %.0f render %.0f poll %.0f dt %.3f draw %d lead %.2f margin %.2f ph %.0f %.0f %.0f %.0f\n",
                                 t0 * 1e3, (te - t0) * 1e6, (tw - t0) * 1e6, (tp - tr) * 1e6, (te - tp) * 1e6, dt * 1e3,
                                 divDraw ? 1 : 0, (divCost + divMargin) * 1e3, divMargin * 1e3, ph[0], ph[1], ph[2], ph[3]);
                    static unsigned lines = 0;
                    if (++lines % 240 == 0)
                        std::fflush(loopLog);
                }
            }
        }
    }
    /* Only work on Desktop
     *  Director::renderFrame is really one frame logic
     *  when we want to close the window, we should call Director::end();
     *  then call Director::renderFrame to do release of internal resources
     */
    if (renderView->isGfxContextReady())
    {
        director->end();
        director->renderFrame();
        director = nullptr;
    }
    renderView->release();
    return EXIT_SUCCESS;
}

void Application::setAnimationInterval(float interval)
{
    // TODO do something else
    _animationInterval =
        std::chrono::nanoseconds{static_cast<std::chrono::nanoseconds::rep>(std::nano::den * interval)};
}

Application::Platform Application::getTargetPlatform()
{
    return Platform::Linux;
}

std::string Application::getVersion()
{
    return "";
}

bool Application::openURL(std::string_view url)
{
    std::string op = std::string("xdg-open '").append(url).append("'");
    return system(op.c_str()) == 0;
}

const char* Application::getCurrentLanguageCode()
{
    static char code[3] = {0};
    const char* first   = getenv("LANG");
    if (!first)
        return "en";
    auto last = strchr(first, '_');
    if (!last || (last - first) < 2)
        return "en";
    code[0] = first[0];
    code[1] = first[1];
    code[2] = '\0';
    return code;
}

LanguageType Application::getCurrentLanguage()
{
    auto langCode = getCurrentLanguageCode();

    return utils::getLanguageTypeByISO2(langCode);
}

}  // namespace ax
