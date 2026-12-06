/****************************************************************************
Copyright (c) 2010 cocos2d-x.org
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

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
#include "axmol/base/InputSystem.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "axmol/base/EventType.h"
#include "axmol/base/CustomEvent.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/platform/Application.h"
#include "axmol/platform/android/RenderView-android.h"
#include "axmol/base/text_utils.h"
#include "axmol/platform/android/jni/JniHelper.h"
#include "axmol/rhi/DriverContext.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/tlx/static_vector.hpp"

#include <android/log.h>
#include <android/looper.h>
#include <android/native_window_jni.h>
#include <dlfcn.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

using namespace ax;

namespace ax { extern bool g_axDrawDivide; extern bool g_axDrawDivideActive; extern bool g_axFrameWillDraw; }   // (Director.cpp)

// OpenDash Draw Divide on Android (option 9005): a loop draws only after a vsync since the last drawn frame. Vsyncs come from
// AChoreographer (API 24+, looked up at run time; minimum SDK is 23); without it, one refresh of summed delta (60 Hz assumed).
namespace
{
struct AChoreographer;
using FrameCb64  = void (*)(int64_t, void*);
using FrameCb    = void (*)(long, void*);
AChoreographer* (*p_chGetInstance)()                    = nullptr;
void (*p_chPost64)(AChoreographer*, FrameCb64, void*)   = nullptr;
void (*p_chPost)(AChoreographer*, FrameCb, void*)       = nullptr;
AChoreographer* s_choreographer                         = nullptr;
std::atomic<uint64_t> s_vsyncs{0};       // vsyncs seen
std::atomic<int64_t> s_vsyncNs{0};       // the newest one's time (CLOCK_MONOTONIC ns)
std::atomic<int64_t> s_periodNs{0};      // the measured refresh period (EMA of the intervals)
std::atomic<bool> s_vsyncWanted{false};  // Draw Divide wants the vsyncs (the callback stops re-posting itself without)
std::atomic<bool> s_vsyncPosted{false};

void onVsync(int64_t ns)
{
    const int64_t prev = s_vsyncNs.exchange(ns, std::memory_order_relaxed);
    const int64_t p    = s_periodNs.load(std::memory_order_relaxed);
    if (prev > 0 && ns > prev)
    {
        const double d = (double)(ns - prev);
        if (p <= 0)
            s_periodNs.store((int64_t)d, std::memory_order_relaxed);
        else
        {
            const long long n = std::max(1LL, std::llround(d / (double)p));
            const double one  = d / (double)n;
            if (n <= 4 && one > 0.5 * (double)p && one < 1.5 * (double)p)
                s_periodNs.store((int64_t)((double)p + 0.05 * (one - (double)p)), std::memory_order_relaxed);
        }
    }
    s_vsyncs.fetch_add(1, std::memory_order_relaxed);
}
void postVsync();
void vsyncCb64(int64_t ns, void*) { onVsync(ns); postVsync(); }
void vsyncCb(long ns, void*) { onVsync((int64_t)ns); postVsync(); }
void postVsync()
{
    if (!s_vsyncWanted.load(std::memory_order_relaxed) || !s_choreographer)
    {
        s_vsyncPosted = false;
        return;
    }
    s_vsyncPosted = true;
    if (p_chPost64)
        p_chPost64(s_choreographer, vsyncCb64, nullptr);
    else
        p_chPost(s_choreographer, vsyncCb, nullptr);
}

// (once) the choreographer thread; false = no AChoreographer on this device
bool startVsyncThread()
{
    static int state = 0;   // 0 not tried, 1 running, -1 unavailable
    if (state != 0)
        return state > 0;
    state     = -1;
    void* lib = dlopen("libandroid.so", RTLD_NOW);
    if (!lib)
        return false;
    p_chGetInstance = reinterpret_cast<AChoreographer* (*)()>(dlsym(lib, "AChoreographer_getInstance"));
    p_chPost64      = reinterpret_cast<void (*)(AChoreographer*, FrameCb64, void*)>(dlsym(lib, "AChoreographer_postFrameCallback64"));
    p_chPost        = reinterpret_cast<void (*)(AChoreographer*, FrameCb, void*)>(dlsym(lib, "AChoreographer_postFrameCallback"));
    if (!p_chGetInstance || (!p_chPost64 && !p_chPost))
        return false;
    state = 1;
    std::thread([] {
        ALooper_prepare(0);
        s_choreographer = p_chGetInstance();
        for (;;)
        {
            if (s_vsyncWanted.load(std::memory_order_relaxed) && !s_vsyncPosted.load(std::memory_order_relaxed))
                postVsync();
            ALooper_pollOnce(50, nullptr, nullptr, nullptr);   // (callbacks run in here; 50 ms: notice a re-enable)
        }
    }).detach();
    return true;
}

void odDrawDivideFrame()
{
    static uint64_t s_drawnFor = 0;
    static double s_accum      = 0.0;
    static int64_t s_lastNs    = 0;
    auto director              = ax::Director::getInstance();
    const bool want            = ax::g_axDrawDivide && !ax::Application::getContextAttrs().vsync;
    s_vsyncWanted.store(want, std::memory_order_relaxed);
    const bool clock          = want && startVsyncThread();
    const int64_t periodNs    = clock ? s_periodNs.load(std::memory_order_relaxed) : 0;
    const double refreshSec   = periodNs > 0 ? (double)periodNs * 1e-9 : 1.0 / 60.0;
    const bool divide         = want && (double)director->getAnimationInterval() < 0.95 * refreshSec;
    ax::g_axDrawDivideActive  = divide;
    ax::g_axFrameWillDraw     = true;
    const int64_t nowNs       = (int64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::steady_clock::now().time_since_epoch()).count();
    const double sinceLast    = s_lastNs > 0 ? (double)(nowNs - s_lastNs) * 1e-9 : 0.0;
    s_lastNs                  = nowNs;
    if (!divide)
    {
        s_accum = 0.0;
        return;
    }
    if (clock && periodNs > 0)
    {
        // (a vsync since the last drawn frame: draw now - one present per vsync)
        const uint64_t v      = s_vsyncs.load(std::memory_order_relaxed);
        ax::g_axFrameWillDraw = v != s_drawnFor;
        if (ax::g_axFrameWillDraw)
            s_drawnFor = v;
    }
    else
    {
        s_accum += sinceLast;
        ax::g_axFrameWillDraw = s_accum >= refreshSec;
        if (ax::g_axFrameWillDraw)
            s_accum = std::min(s_accum - refreshSec, refreshSec);
    }
}
}   // namespace

static ANativeWindow* s_nativeWindow;

static constexpr int AX_MAX_TOUCHES = 10;

ANativeWindow* axmolGetANativeWindow()
{
    return s_nativeWindow;
}

static void axmolDispatchContextLost(bool isWarmStart)
{
#if AX_ENABLE_RESTART_APPLICATION_ON_CONTEXT_LOST
    auto director = ax::Director::getInstance();
    ax::CustomEvent recreatedEvent(EVENT_APP_RESTARTING);
    director->getEventDispatcher()->dispatchEvent(&recreatedEvent, true);

    //  Pop to root scene, replace with an empty scene, and clear all cached data before restarting
    director->popToRootScene();
    auto rootScene = Scene::create();
    director->replaceScene(rootScene);
    director->purgeCachedData();

    JniHelper::callStaticVoidMethod("dev/axmol/lib/AxmolEngine", "restartProcess");
#endif

    if (isWarmStart)
    {
        auto director = ax::Director::getInstance();
        ax::CustomEvent warmStartEvent(EVENT_APP_WARM_START);
        director->getEventDispatcher()->dispatchEvent(&warmStartEvent, true);
    }
}

#define KEYCODE_BACK        0x04
#define KEYCODE_MENU        0x52
#define KEYCODE_DPAD_UP     0x13
#define KEYCODE_DPAD_DOWN   0x14
#define KEYCODE_DPAD_LEFT   0x15
#define KEYCODE_DPAD_RIGHT  0x16
#define KEYCODE_ENTER       0x42
#define KEYCODE_PLAY        0x7e
#define KEYCODE_DPAD_CENTER 0x17

// Android KeyEvent codes -> the keys GLFW gives on desktop (D-pad = arrows; Back and Escape = Escape)
static const std::unordered_map<int, ax::KeyboardEvent::KeyCode> g_keyCodeMap = {
    {4, ax::KeyboardEvent::KeyCode::KEY_ESCAPE},
    {82, ax::KeyboardEvent::KeyCode::KEY_MENU},
    {19, ax::KeyboardEvent::KeyCode::KEY_UP_ARROW},
    {20, ax::KeyboardEvent::KeyCode::KEY_DOWN_ARROW},
    {21, ax::KeyboardEvent::KeyCode::KEY_LEFT_ARROW},
    {22, ax::KeyboardEvent::KeyCode::KEY_RIGHT_ARROW},
    {66, ax::KeyboardEvent::KeyCode::KEY_ENTER},
    {126, ax::KeyboardEvent::KeyCode::KEY_PLAY},
    {23, ax::KeyboardEvent::KeyCode::KEY_DPAD_CENTER},
    {111, ax::KeyboardEvent::KeyCode::KEY_ESCAPE},
    {62, ax::KeyboardEvent::KeyCode::KEY_SPACE},
    {61, ax::KeyboardEvent::KeyCode::KEY_TAB},
    {67, ax::KeyboardEvent::KeyCode::KEY_BACKSPACE},
    {112, ax::KeyboardEvent::KeyCode::KEY_DELETE},
    {124, ax::KeyboardEvent::KeyCode::KEY_INSERT},
    {122, ax::KeyboardEvent::KeyCode::KEY_HOME},
    {123, ax::KeyboardEvent::KeyCode::KEY_END},
    {92, ax::KeyboardEvent::KeyCode::KEY_PG_UP},
    {93, ax::KeyboardEvent::KeyCode::KEY_PG_DOWN},
    {59, ax::KeyboardEvent::KeyCode::KEY_LEFT_SHIFT},
    {60, ax::KeyboardEvent::KeyCode::KEY_RIGHT_SHIFT},
    {113, ax::KeyboardEvent::KeyCode::KEY_LEFT_CTRL},
    {114, ax::KeyboardEvent::KeyCode::KEY_RIGHT_CTRL},
    {57, ax::KeyboardEvent::KeyCode::KEY_LEFT_ALT},
    {58, ax::KeyboardEvent::KeyCode::KEY_RIGHT_ALT},
    {117, ax::KeyboardEvent::KeyCode::KEY_HYPER},
    {118, ax::KeyboardEvent::KeyCode::KEY_HYPER},
    {115, ax::KeyboardEvent::KeyCode::KEY_CAPS_LOCK},
    {68, ax::KeyboardEvent::KeyCode::KEY_GRAVE},
    {69, ax::KeyboardEvent::KeyCode::KEY_MINUS},
    {70, ax::KeyboardEvent::KeyCode::KEY_EQUAL},
    {71, ax::KeyboardEvent::KeyCode::KEY_LEFT_BRACKET},
    {72, ax::KeyboardEvent::KeyCode::KEY_RIGHT_BRACKET},
    {73, ax::KeyboardEvent::KeyCode::KEY_BACK_SLASH},
    {74, ax::KeyboardEvent::KeyCode::KEY_SEMICOLON},
    {75, ax::KeyboardEvent::KeyCode::KEY_APOSTROPHE},
    {76, ax::KeyboardEvent::KeyCode::KEY_SLASH},
    {55, ax::KeyboardEvent::KeyCode::KEY_COMMA},
    {56, ax::KeyboardEvent::KeyCode::KEY_PERIOD},
    {160, ax::KeyboardEvent::KeyCode::KEY_KP_ENTER},
    {29, ax::KeyboardEvent::KeyCode::KEY_A},
    {30, ax::KeyboardEvent::KeyCode::KEY_B},
    {31, ax::KeyboardEvent::KeyCode::KEY_C},
    {32, ax::KeyboardEvent::KeyCode::KEY_D},
    {33, ax::KeyboardEvent::KeyCode::KEY_E},
    {34, ax::KeyboardEvent::KeyCode::KEY_F},
    {35, ax::KeyboardEvent::KeyCode::KEY_G},
    {36, ax::KeyboardEvent::KeyCode::KEY_H},
    {37, ax::KeyboardEvent::KeyCode::KEY_I},
    {38, ax::KeyboardEvent::KeyCode::KEY_J},
    {39, ax::KeyboardEvent::KeyCode::KEY_K},
    {40, ax::KeyboardEvent::KeyCode::KEY_L},
    {41, ax::KeyboardEvent::KeyCode::KEY_M},
    {42, ax::KeyboardEvent::KeyCode::KEY_N},
    {43, ax::KeyboardEvent::KeyCode::KEY_O},
    {44, ax::KeyboardEvent::KeyCode::KEY_P},
    {45, ax::KeyboardEvent::KeyCode::KEY_Q},
    {46, ax::KeyboardEvent::KeyCode::KEY_R},
    {47, ax::KeyboardEvent::KeyCode::KEY_S},
    {48, ax::KeyboardEvent::KeyCode::KEY_T},
    {49, ax::KeyboardEvent::KeyCode::KEY_U},
    {50, ax::KeyboardEvent::KeyCode::KEY_V},
    {51, ax::KeyboardEvent::KeyCode::KEY_W},
    {52, ax::KeyboardEvent::KeyCode::KEY_X},
    {53, ax::KeyboardEvent::KeyCode::KEY_Y},
    {54, ax::KeyboardEvent::KeyCode::KEY_Z},
    {7, ax::KeyboardEvent::KeyCode::KEY_0},
    {8, ax::KeyboardEvent::KeyCode::KEY_1},
    {9, ax::KeyboardEvent::KeyCode::KEY_2},
    {10, ax::KeyboardEvent::KeyCode::KEY_3},
    {11, ax::KeyboardEvent::KeyCode::KEY_4},
    {12, ax::KeyboardEvent::KeyCode::KEY_5},
    {13, ax::KeyboardEvent::KeyCode::KEY_6},
    {14, ax::KeyboardEvent::KeyCode::KEY_7},
    {15, ax::KeyboardEvent::KeyCode::KEY_8},
    {16, ax::KeyboardEvent::KeyCode::KEY_9},
    {131, ax::KeyboardEvent::KeyCode::KEY_F1},
    {132, ax::KeyboardEvent::KeyCode::KEY_F2},
    {133, ax::KeyboardEvent::KeyCode::KEY_F3},
    {134, ax::KeyboardEvent::KeyCode::KEY_F4},
    {135, ax::KeyboardEvent::KeyCode::KEY_F5},
    {136, ax::KeyboardEvent::KeyCode::KEY_F6},
    {137, ax::KeyboardEvent::KeyCode::KEY_F7},
    {138, ax::KeyboardEvent::KeyCode::KEY_F8},
    {139, ax::KeyboardEvent::KeyCode::KEY_F9},
    {140, ax::KeyboardEvent::KeyCode::KEY_F10},
    {141, ax::KeyboardEvent::KeyCode::KEY_F11},
    {142, ax::KeyboardEvent::KeyCode::KEY_F12},
};

struct TouchPoint
{
    intptr_t id;
    float x;
    float y;
    float pressure;
};

extern "C" {

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeOnSurfaceCreated(JNIEnv* env,
                                                                             jclass,
                                                                             jobject surface,
                                                                             jint w,
                                                                             jint h,
                                                                             jboolean isWarmStart)
{
    if (s_nativeWindow)
        ANativeWindow_release(s_nativeWindow);

    s_nativeWindow = ANativeWindow_fromSurface(env, surface);
    if (s_nativeWindow == nullptr)
    {
        AXLOGW(
            "ANativeWindow_fromSurface failed: surface={}, "
            "windowSize=({} x {}), threadId={}",
            fmt::ptr(surface), static_cast<int>(w), static_cast<int>(h), (long)gettid());
        return;
    }

    AXLOGI(
        "ANativeWindow_fromSurface success: window={}, "
        "size=({} x {})",
        fmt::ptr(s_nativeWindow), static_cast<int>(w), static_cast<int>(h));

    auto director   = ax::Director::getInstance();
    auto renderView = director->getRenderView();
    if (!renderView)
    {
        renderView = ax::RenderView::createWithRect("axmol3",
                                                    Rect{ax::Rect{0, 0, static_cast<float>(w), static_cast<float>(h)}});
        director->setRenderView(renderView);

        auto axmolApp = ax::ApplicationCore::getInstance();
        axmolApp->run();
    }
    else
    {
        if (rhi::DriverContext::isVulkan())
        {
            static_cast<ax::RenderView*>(renderView)->recreateVkSurface(true);
        }
        else
        {
            axdrv->resetState();
            director->resetMatrixStack();
            ax::CustomEvent recreatedEvent(EVENT_RENDERER_RECREATED);
            director->getEventDispatcher()->dispatchEvent(&recreatedEvent, true);
            director->setRenderDefaults();
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
            ax::VolatileTextureMgr::reloadAllTextures();
            axmolDispatchContextLost(isWarmStart);
#endif
        }
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeOnSurfaceChanged(JNIEnv*, jclass, jint w, jint h)
{
    auto director   = ax::Director::getInstance();
    auto renderView = director->getRenderView();
    if (renderView)
    {
        renderView->updateRenderSurface(w, h, ax::RenderView::AllUpdates);
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeRenderFrame(JNIEnv*, jclass)
{
    odDrawDivideFrame();   // (OpenDash Draw Divide: whether this loop draws - below)
    ax::Director::getInstance()->renderFrame();
}

extern "C++" { namespace ax { extern double g_axPointerEventTime; } }   // (Director.cpp; this file is extern "C")

// OpenDash: eventTimeNs = MotionEvent's event time (uptime = CLOCK_MONOTONIC = steady_clock here): the touch's real time
// for Click Between Steps - the task itself only runs at the next frame boundary
JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeTouchBegin(JNIEnv* env,
                                                                       jclass,
                                                                       jint id,
                                                                       jfloat x,
                                                                       jfloat y,
                                                                       jfloat pressure,
                                                                       jlong eventTimeNs)
{
    auto director = ax::Director::getInstance();

    director->postTask(
        [pos = Vec2{x, y}, t = (double)eventTimeNs * 1e-9,
         state = ax::PointerInputState{.id       = static_cast<intptr_t>(id),
                                       .pressure = static_cast<float>(pressure),
                                       .type     = ax::PointerType::Touch}]() {
        ax::g_axPointerEventTime = t;
        ax::InputSystem::getInstance()->handlePointerDown(pos, state);
        ax::g_axPointerEventTime = 0.0;
    },
        Director::TaskTiming::FrameBoundary);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeOnWindowFocusChanged(JNIEnv* env,
                                                                                 jobject thiz,
                                                                                 jboolean has_focus)
{
    if (!has_focus)
    {
        ax::InputSystem::getInstance()->resetInput();
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeTouchEnd(JNIEnv* env,
                                                                     jclass,
                                                                     jint id,
                                                                     jfloat x,
                                                                     jfloat y,
                                                                     jfloat pressure,
                                                                     jlong eventTimeNs)
{
    auto director = ax::Director::getInstance();

    director->postTask(
        [pos = Vec2{x, y}, t = (double)eventTimeNs * 1e-9,
         state = ax::PointerInputState{.id       = static_cast<intptr_t>(id),
                                       .pressure = static_cast<float>(pressure),
                                       .type     = ax::PointerType::Touch}]() {
        ax::g_axPointerEventTime = t;
        ax::InputSystem::getInstance()->handlePointerUp(pos, state);
        ax::g_axPointerEventTime = 0.0;
    },
        Director::TaskTiming::FrameBoundary);
}

// ==============================================================================
// 2. Multi-Pointer Events (Zero-Copy)
// ==============================================================================
JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeTouchesMove(JNIEnv* env,
                                                                        jclass,
                                                                        jintArray jIds,
                                                                        jfloatArray jXs,
                                                                        jfloatArray jYs,
                                                                        jfloatArray jPressures,
                                                                        jint size)
{
    if (size <= 0)
        return;

    jint* ids         = (jint*)env->GetPrimitiveArrayCritical(jIds, nullptr);
    jfloat* xs        = (jfloat*)env->GetPrimitiveArrayCritical(jXs, nullptr);
    jfloat* ys        = (jfloat*)env->GetPrimitiveArrayCritical(jYs, nullptr);
    jfloat* pressures = (jfloat*)env->GetPrimitiveArrayCritical(jPressures, nullptr);

    size = std::min(size, AX_MAX_TOUCHES);

    tlx::static_vector<TouchPoint, AX_MAX_TOUCHES> touchPoints;
    if (ids && xs && ys && pressures)
    {
        for (int i = 0; i < size; ++i)
            touchPoints.push_back(
                {.id = static_cast<intptr_t>(ids[i]), .x = xs[i], .y = ys[i], .pressure = pressures[i]});
    }

    if (pressures)
        env->ReleasePrimitiveArrayCritical(jPressures, pressures, JNI_ABORT);
    if (ys)
        env->ReleasePrimitiveArrayCritical(jYs, ys, JNI_ABORT);
    if (xs)
        env->ReleasePrimitiveArrayCritical(jXs, xs, JNI_ABORT);
    if (ids)
        env->ReleasePrimitiveArrayCritical(jIds, ids, JNI_ABORT);

    ax::Director::getInstance()->postTask([touchPoints = std::move(touchPoints)]() {
        auto inputSys = ax::InputSystem::getInstance();
        for (auto& touchPoint : touchPoints)
        {
            auto state = ax::PointerInputState{
                .id = touchPoint.id, .pressure = touchPoint.pressure, .type = ax::PointerType::Touch};
            inputSys->handlePointerMove(Vec2(touchPoint.x, touchPoint.y), state);
        }
    }, Director::TaskTiming::FrameBoundary);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeTouchesCancel(JNIEnv* env,
                                                                          jclass,
                                                                          jintArray jIds,
                                                                          jfloatArray jXs,
                                                                          jfloatArray jYs,
                                                                          jfloatArray jPressures,
                                                                          jint size)
{
    if (size <= 0)
        return;

    jint* ids         = (jint*)env->GetPrimitiveArrayCritical(jIds, nullptr);
    jfloat* xs        = (jfloat*)env->GetPrimitiveArrayCritical(jXs, nullptr);
    jfloat* ys        = (jfloat*)env->GetPrimitiveArrayCritical(jYs, nullptr);
    jfloat* pressures = (jfloat*)env->GetPrimitiveArrayCritical(jPressures, nullptr);

    size = std::min(size, AX_MAX_TOUCHES);

    tlx::static_vector<TouchPoint, AX_MAX_TOUCHES> touchPoints;
    if (ids && xs && ys && pressures)
    {
        for (int i = 0; i < size; ++i)
            touchPoints.push_back(
                {.id = static_cast<intptr_t>(ids[i]), .x = xs[i], .y = ys[i], .pressure = pressures[i]});
    }

    if (pressures)
        env->ReleasePrimitiveArrayCritical(jPressures, pressures, JNI_ABORT);
    if (ys)
        env->ReleasePrimitiveArrayCritical(jYs, ys, JNI_ABORT);
    if (xs)
        env->ReleasePrimitiveArrayCritical(jXs, xs, JNI_ABORT);
    if (ids)
        env->ReleasePrimitiveArrayCritical(jIds, ids, JNI_ABORT);

    ax::Director::getInstance()->postTask([touchPoints = std::move(touchPoints)]() {
        auto inputSys = ax::InputSystem::getInstance();
        for (auto& touchPoint : touchPoints)
        {
            auto state = ax::PointerInputState{
                .id = touchPoint.id, .pressure = touchPoint.pressure, .type = ax::PointerType::Touch};
            inputSys->handlePointerCancel(Vec2(touchPoint.x, touchPoint.y), state);
        }
    }, Director::TaskTiming::FrameBoundary);
}

JNIEXPORT jboolean JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeKeyEvent(JNIEnv*,
                                                                         jclass,
                                                                         jint keyCode,
                                                                         jboolean isPressed)
{
    auto iterKeyCode = g_keyCodeMap.find(keyCode);
    if (iterKeyCode == g_keyCodeMap.end())
    {
        return JNI_FALSE;
    }

    ax::InputSystem::getInstance()->handleKeyEvent(iterKeyCode->second,
                                                   isPressed ? InputPhase::KeyDown : InputPhase::KeyUp);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeIsGameKey(JNIEnv*, jclass, jint keyCode)
{
    return g_keyCodeMap.contains(keyCode) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeKeyPhase(JNIEnv*, jclass, jint keyCode, jint phase)
{
    auto it = g_keyCodeMap.find(keyCode);
    if (it == g_keyCodeMap.end())
        return;
    ax::InputSystem::getInstance()->handleKeyEvent(
        it->second, phase == 0 ? InputPhase::KeyUp : phase == 2 ? InputPhase::KeyRepeat : InputPhase::KeyDown);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeOnPause(JNIEnv*, jclass)
{
    if (Director::getInstance()->getRenderView())
    {
        Application::getInstance()->applicationDidEnterBackground();
        ax::CustomEvent backgroundEvent(EVENT_COME_TO_BACKGROUND);
        ax::Director::getInstance()->getEventDispatcher()->dispatchEvent(&backgroundEvent, true);
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeOnResume(JNIEnv*, jclass)
{
    if (Director::getInstance()->getRenderView())
    {
        Application::getInstance()->applicationWillEnterForeground();
        ax::CustomEvent foregroundEvent(EVENT_COME_TO_FOREGROUND);
        ax::Director::getInstance()->getEventDispatcher()->dispatchEvent(&foregroundEvent, true);
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeInsertText(JNIEnv* env, jclass, jstring text)
{
    std::string strValue = ax::text_utils::getStringUTFCharsJNI(env, text);
    ax::InputSystem::getInstance()->dispatchInsertText(strValue);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeDeleteBackward(JNIEnv*, jclass, jint numChars)
{
    ax::InputSystem::getInstance()->dispatchDeleteBackward(static_cast<unsigned int>(numChars));
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeSoftInputShow(JNIEnv* env,
                                                                          jclass,
                                                                          jfloat x,
                                                                          jfloat y,
                                                                          jfloat width,
                                                                          jfloat height,
                                                                          jfloat duration)
{
    if (auto inputSys = ax::InputSystem::getInstance())
    {
        inputSys->onPlatformKeyboardWillShow(x, y, width, height, duration);
        inputSys->onPlatformKeyboardDidShow();
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativeSoftInputHide(JNIEnv*, jclass, float duration)
{
    if (auto inputSys = ax::InputSystem::getInstance())
    {
        inputSys->onPlatformKeyboardWillHide(duration);
        inputSys->onPlatformKeyboardDidHide();
    }
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolPlayer_nativePerformEditAction(JNIEnv*, jclass, int action)
{
    ax::InputSystem::getInstance()->dispatchPerformEditAction(static_cast<ax::EditAction>(action));
}
}
