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

#include "axmol/platform/PlatformConfig.h"
#if AX_ENABLE_WGPU
#    include "axmol/rhi/webgpu/UtilsWGPU.h"
#    include "axmol/rhi/DriverContext.h"
#endif
#if AX_TARGET_PLATFORM == AX_PLATFORM_WASM

#    include "axmol/platform/wasm/Application-wasm.h"
#    include "axmol/platform/wasm/devtools-wasm.h"
#    include <unistd.h>
#    include <sys/time.h>
#    include <string>
#    include <algorithm>
#    include <cmath>
#    include "axmol/base/Director.h"
#    include "axmol/base/Utils.h"
#    include "axmol/platform/FileUtils.h"
#    include "axmol/platform/Device.h"
#    include "axmol/tlx/utility.hpp"
#    include <emscripten/emscripten.h>

extern void _axmolPerformFrameBoundaryTasks();

extern void axmol_wasm_app_exit();

namespace ax
{
static void onPageHidden(bool hidden);
}

extern "C" {
//
EMSCRIPTEN_KEEPALIVE void axmol_hdoc_visibilitychange(bool hidden)
{
    ax::onPageHidden(hidden);
    ax::CustomEvent event(hidden ? EVENT_COME_TO_BACKGROUND : EVENT_COME_TO_FOREGROUND);
    ax::Director::getInstance()->getEventDispatcher()->dispatchEvent(&event, true);
}

// webglcontextlost
EMSCRIPTEN_KEEPALIVE void axmol_webglcontextlost()
{
    AXLOGI("receive event: webglcontextlost");
}

// webglcontextrestored
EMSCRIPTEN_KEEPALIVE void axmol_webglcontextrestored()
{
    AXLOGI("receive event: webglcontextrestored");

    auto director = ax::Director::getInstance();
    axdrv->resetState();
    director->resetMatrixStack();
    ax::CustomEvent recreatedEvent(EVENT_RENDERER_RECREATED);
    director->getEventDispatcher()->dispatchEvent(&recreatedEvent, true);
    director->setRenderDefaults();
#    if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    ax::VolatileTextureMgr::reloadAllTextures();
#    endif
}

EMSCRIPTEN_KEEPALIVE void axmol_dev_pause()
{
    ax::DevToolsImpl::getInstance()->pause();
}

EMSCRIPTEN_KEEPALIVE void axmol_dev_resume()
{
    ax::DevToolsImpl::getInstance()->resume();
}

EMSCRIPTEN_KEEPALIVE void axmol_dev_step()
{
    ax::DevToolsImpl::getInstance()->step();
}
}

namespace ax
{

static int64_t NANOSECONDSPERSECOND      = 1000000000LL;
static int64_t NANOSECONDSPERMICROSECOND = 1000000LL;
static int64_t FPS_CONTROL_THRESHOLD     = static_cast<int64_t>(1.0f / 1200.0f * NANOSECONDSPERSECOND);

static Director* __director;

static int s_targetFPS        = 0;    // 0 = follow browser refresh rate
// OpenDash: requestAnimationFrame by default ("Unlock FPS" lifts the 60 cap up to one frame per refresh)
static bool s_unlocked     = false;
static bool s_loopRunning  = false;
// OpenDash: "?uncapped" (or OPENDASH_WEB_UNCAPPED=1) + Unlock FPS, no V-sync: the loop runs on tasks, up to the FPS target
static bool s_uncappedSwitch = false;
static bool s_pageHidden     = false;
static bool s_immediate      = false;  // the loop runs on tasks
static bool wantImmediate()
{
    return s_uncappedSwitch && s_unlocked && !s_pageHidden && !Application::getContextAttrs().vsync;
}
static void applyLoopTiming()
{
    if (!s_loopRunning)
        return;
    s_immediate = wantImmediate();
    if (s_immediate)
        emscripten_set_main_loop_timing(EM_TIMING_SETIMMEDIATE, 0);
    else
        emscripten_set_main_loop_timing(EM_TIMING_RAF, 1);
}
// a hidden page goes back to requestAnimationFrame, which the browser pauses
static void onPageHidden(bool hidden)
{
    s_pageHidden = hidden;
    applyLoopTiming();
}
static double s_lastFrameTime = 0.0;  // ms
static double s_accumulator   = 0.0;  // ms
// OpenDash frame pacing (requestAnimationFrame mode):
static double s_sinceRender   = 0.0;  // ms of frame time since the last rendered frame (= the game's delta)
static double s_refreshMs     = 0.0;  // the display's refresh interval (running estimate)
static int s_refreshesWaited  = 0;    // whole-divisor pacing: refreshes since the last rendered frame

static bool renderFrame(double sinceMs);

// OpenDash: the frame time. In rAF mode use the refresh's own timestamp (document.timeline's current time equals it during
// the callback); performance.now() jitters by 0.1-2 ms, which skipped capped frames and made the 240 Hz steps stutter.
static double frameNowMs()
{
    if (!s_immediate)
    {
        const double t = EM_ASM_DOUBLE({
            var t = document.timeline ? document.timeline.currentTime : null;
            return (typeof t === 'number' && t > 0) ? t : -1;
        });
        if (t > 0.0)
            return t;
    }
    return emscripten_get_now();
}

static void updateFrame()
{
    if (wantImmediate() != s_immediate)  // (Vertical Sync switched in the options)
        applyLoopTiming();
    double now = frameNowMs();  // current time in ms
    _axmolPerformFrameBoundaryTasks();  // Perform any pending frame boundary tasks before processing the next frame.

    // First frame: render immediately
    if (s_lastFrameTime <= 0.0) [[unlikely]]
    {
        renderFrame(0.0);
        s_lastFrameTime = now;
        return;
    }

    double delta    = now - s_lastFrameTime;
    if (delta <= 0.0) [[unlikely]]
        return;   // (no new refresh yet)
    s_lastFrameTime = now;
    s_sinceRender += delta;

    // Protect against long suspension (e.g. tab inactive for seconds/minutes)
    if (delta > 1000.0) [[unlikely]]
    {
        s_accumulator = 0.0;
        s_refreshesWaited = 0;
        if (renderFrame(s_sinceRender)) s_sinceRender = 0.0;
        return;
    }

    // on tasks ("?uncapped"): a frame once the FPS target's interval has passed, by the clock
    if (s_immediate)
    {
        const double targetInterval = s_targetFPS > 0 ? 1000.0 / s_targetFPS : 0.0;
        s_accumulator += delta;
        if (s_accumulator >= targetInterval && renderFrame(s_sinceRender))
        {
            s_sinceRender = 0.0;
            s_accumulator = targetInterval > 0.0 ? std::min(s_accumulator - targetInterval, targetInterval) : 0.0;
        }
        return;
    }

    // If targetFPS is 0, follow browser refresh rate directly. OpenDash: so does vertical sync (Video Options 0030), as in
    // GD's CCApplication::run (PC libcocos2d 0x75e30): the swap paces the loop and the frame-rate target is ignored.
    if (s_targetFPS <= 0 || Application::getContextAttrs().vsync)
    {
        if (renderFrame(s_sinceRender)) s_sinceRender = 0.0;
        return;
    }

    double targetInterval = 1000.0 / s_targetFPS;

    // requestAnimationFrame, capped at a target (GD's default 60; a target at or above the refresh rate renders every
    // refresh). The refresh interval: a running estimate; a sample under half of it, or 16 longer ones in a row, reset it.
    static int s_longRun = 0;
    if (s_refreshMs <= 0.0 || delta < 0.5 * s_refreshMs || (delta >= 1.5 * s_refreshMs && ++s_longRun >= 16))
    {
        s_refreshMs = delta;
        s_longRun   = 0;
    }
    else if (delta < 1.5 * s_refreshMs)
    {
        s_refreshMs += 0.05 * (delta - s_refreshMs);
        s_longRun = 0;
    }
    const int refreshes = std::max(1, (int)std::lround(delta / s_refreshMs));
    // a refresh rate that is (within 5%) a whole multiple of the target: exactly every k-th refresh (60 fps on 60 / 120 /
    // 240 Hz). The accumulator alone dropped a frame every few seconds when the display ran a hair faster than k x target.
    const int k = (int)std::lround(targetInterval / s_refreshMs);
    if (k >= 1 && std::fabs(k * s_refreshMs - targetInterval) <= 0.05 * targetInterval)
    {
        s_accumulator = 0.0;
        s_refreshesWaited += refreshes;
        if (s_refreshesWaited >= k && renderFrame(s_sinceRender))
        {
            s_sinceRender     = 0.0;
            s_refreshesWaited = 0;
        }
        return;
    }
    // otherwise (60 fps on 144 / 165 Hz) average the target: render on the refresh nearest each target time (up to half a
    // refresh early) - the 2- / 3-refresh cadence is the display's, and each frame's delta is the time it really covers
    s_refreshesWaited = 0;
    s_accumulator += delta;
    if (s_accumulator + 0.5 * s_refreshMs >= targetInterval && renderFrame(s_sinceRender))
    {
        s_sinceRender = 0.0;
        s_accumulator = std::clamp(s_accumulator - targetInterval, -targetInterval, targetInterval);
    }
}

// (false: skipped - the GPU is behind)
static bool renderFrame(double sinceMs)
{
#if AX_ENABLE_WGPU
    // (WebGPU: no GPU backpressure - wait for the GPU like a GL driver would, by skipping this turn of the loop)
    if (ax::rhi::wgpu::g_framesInFlight >= ax::rhi::wgpu::MAX_GPU_FRAMES_IN_FLIGHT && ax::rhi::DriverContext::isWebGPU())
    {
        static uint32_t s_gpuWaits = 0;   // (Module.odGpuWaits: loop turns spent waiting on the GPU - tools/web_bench.py)
        if ((++s_gpuWaits & 63) == 0)
            EM_ASM({ Module['odGpuWaits'] = $0 >>> 0; }, s_gpuWaits);
        return false;
    }
#endif
    auto director   = __director;
    auto renderView = director->getRenderView();

    // (the frame's delta = the frame time it covers; Director still applies setNextDeltaTimeZero / Smooth Fix / the
    // capture clock to it)
    if (sinceMs > 0.0)
        director->renderFrame(static_cast<float>(sinceMs / 1000.0));
    else
        director->renderFrame();
    renderView->pollEvents();

    if (renderView->windowShouldClose())
    {
        AXLOGI("shuting down axmol wasm app ...");
        emscripten_cancel_main_loop();  // Cancel current loop and set the cleanup one.

        if (renderView->isGfxContextReady())
        {
            director->end();
            director->renderFrame();
        }
        renderView->release();

        axmol_wasm_app_exit();
    }
    return true;
}

static void getCurrentLangISO2(char buf[16])
{
    // clang-format off
    EM_ASM_ARGS(
        {
            var lang = localStorage.getItem('localization_language');
            if (lang == null)
            {
                stringToUTF8(window.navigator.language.replace(/-.*/, ""), $0, 16);
            }
            else
            {
                stringToUTF8(lang, $0, 16);
            }
        },
        buf);
    // clang-format on
}

Application::Application()
{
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
    initContextAttrs();
    // Initialize instance and axmol.
    if (!applicationDidFinishLaunching())
    {
        return 1;
    }

    __director = Director::getInstance();

    // Retain glview to avoid glview being released in the while loop
    __director->getRenderView()->retain();

    /*
    The JavaScript environment will call that function at a specified number
    of frames per second. If called on the main browser thread, setting 0 or
    a negative value as the fps will use the browser’s requestAnimationFrame mechanism
    o call the main loop function. This is HIGHLY recommended if you are doing rendering,
    as the browser’s requestAnimationFrame will make sure you render at a proper smooth rate
    that lines up properly with the browser and monitor.
    */
#    if AX_WASM_TIMING_USE_TIMEOUT
    emscripten_set_main_loop(updateFrame, s_targetFPS, false);
#    else
    emscripten_set_main_loop(updateFrame, -1, false);
    s_uncappedSwitch = EM_ASM_INT({
        var q = new URLSearchParams(location.search);
        return (q.has("uncapped") && q.get("uncapped") !== "0") || (typeof ENV !== "undefined" && ENV["OPENDASH_WEB_UNCAPPED"] === "1") ? 1 : 0;
    }) != 0;
    s_loopRunning = true;
    applyLoopTiming();
#    endif

    return 0;
}

void Application::setAnimationInterval(float interval)
{
    if (interval <= 0.0) [[unlikely]]
    {
        // 0 or negative means follow browser refresh rate
        s_targetFPS = 0;
        s_unlocked  = false;
        applyLoopTiming();
        return;
    }
    const auto desiredFPS = static_cast<int>(std::lround(1 / interval));
    const bool unlocked   = desiredFPS > 61;
    s_targetFPS           = std::clamp(desiredFPS, Device::MIN_REFRESH_RATE, unlocked ? 100000 : Device::MAX_REFRESH_RATE);
    if (unlocked != s_unlocked)
    {
        s_unlocked    = unlocked;
        s_accumulator = 0.0;
        applyLoopTiming();
    }
}

Application::Platform Application::getTargetPlatform()
{
    return Platform::Wasm;
}

std::string Application::getVersion()
{
    return "";
}

bool Application::openURL(std::string_view url)
{
    EM_ASM_ARGS({ window.open(UTF8ToString($0)); }, url.data());

    return true;
}

const char* Application::getCurrentLanguageCode()
{
    static char code[3]    = {0};
    char pLanguageName[16] = {0};
    getCurrentLangISO2(pLanguageName);
    tlx::strlcpy(code, pLanguageName);
    return code;
}

LanguageType Application::getCurrentLanguage()
{
    auto langCode = getCurrentLanguageCode();
    return utils::getLanguageTypeByISO2(langCode);
}

}  // namespace ax

#endif  // AX_TARGET_PLATFORM == AX_PLATFORM_WASM
