namespace ax { extern bool g_axFastMenu; extern bool g_axSmoothFix; extern bool g_axDrawDivide; extern float g_axFixedDelta; extern int g_axFrameRepeat; extern bool (*g_axFrameRepeatStop)(); }   // axmol Director (OpenDash patch): GD Smooth Fix
#include "AppDelegate.h"
#include "ODEnv.h"
#include "MenuLayer.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "axmol/base/EventType.h"
#endif
#include "axmol/network/HttpClient.h"
#include "axmol/platform/FileUtils.h"
#include "VisualCapture.h"
#include "axmol/base/InputSystem.h"
#include "PlayLayer.h"
#include "GameManager.h"
#include "axmol/ui/ScrollView.h"
#include "VideoOptionsLayer.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/KeyboardEventListener.h"
#include "ResourcesLoadingLayer.h"
#include "GDMenu.h"
#include "GameToolbox/log.h"
#include "OdPool.h"
#include <cstdlib>
#include <fmt/format.h>
#include <algorithm>

#include "axmol/platform/RenderView.h"
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"

#include "axmol/audio/AudioEngine.h"
#include "OdOcclusion.h"
#include "AchievementNotifier.h"

USING_NS_AX;

// GD's design resolution: 480 x 320 units
static constexpr float kDesignWidth = 480.f;
static constexpr float kDesignHeight = 320.f;

void AppDelegate::initContextAttrs()
{
	ContextAttrs contextAttrs = {.redBits         = 8,
								 .greenBits       = 8,
								 .blueBits        = 8,
								 .alphaBits       = 8,
								 .depthBits       = 24,
								 .stencilBits     = 8,
								 .multisamplingCount = 0};

	// "Vertical Sync" (gv 0030): the Vulkan swapchain takes it at creation, so a change applies from the next launch.
	contextAttrs.vsync = GameManager::getInstance()->getGameVariable("0030");
	if (odGetenv("OPENDASH_BENCH_NOVSYNC")) contextAttrs.vsync = false;
	if (const char* v = odGetenv("OPENDASH_VSYNC")) contextAttrs.vsync = v[0] == '1';   // (tools/latency_test.py)
	// captures (PrintWindow) need FIFO: an IMMEDIATE grab can return a stale surface without the HUD
	if (odGetenv("OPENDASH_CAPTURE_DIR") && !odGetenv("OPENDASH_CAPTURE_NOVSYNC")) contextAttrs.vsync = true;
	// the discrete GPU on a hybrid machine (axmol's Auto takes the first adapter, the iGPU on Optimus)
	contextAttrs.powerPreference = PowerPreference::HighPerformance;
#ifdef __EMSCRIPTEN__
	// the web build renders at the screen's real pixels (canvas = CSS size x devicePixelRatio), not CSS pixels
	contextAttrs.renderScaleMode = RenderScaleMode::Physical;
#endif

	setContextAttrs(contextAttrs);
}

int AppDelegate::applicationGetRefreshRate()
{
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32 || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
	if (const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor()))
		return mode->refreshRate;
#endif
	return 60;
}

// the design size the current scenes were laid out for (setupDesignResolution); web: kept, letterboxed, while resizing
static ax::Vec2 s_layoutSize;

// Fit the 480 x 320 design to the window: the design height stays fixed in a window at least as wide as the design's
// aspect (it sees more width), the design width in a narrower one (more height).
static void setupDesignResolution(RenderViewCore* view)
{
	const ax::Size window = view->getWindowSize();
	const bool wideWindow = window.height / kDesignHeight <= window.width / kDesignWidth;
	view->setDesignResolutionSize(kDesignWidth, kDesignHeight,
		wideWindow ? ResolutionPolicy::FIXED_HEIGHT : ResolutionPolicy::FIXED_WIDTH);
	s_layoutSize = view->getDesignResolutionSize();
}


// TLS: without a CA bundle yasio/OpenSSL accepts any certificate. Ship Mozilla's (Content/cacert.pem), copied to a real
// file first because OpenSSL can't read from inside the APK.
static void setupTLSVerification()
{
	auto fu = FileUtils::getInstance();
	const std::string dst = fu->getWritablePath() + "cacert.pem";
	const std::string bundled = fu->getStringFromFile("cacert.pem");
	if (bundled.find("-----BEGIN CERTIFICATE-----") == std::string::npos)
	{
		GameToolbox::log("TLS: cacert.pem missing - online requests will fail rather than go unverified");
		return;
	}
	if (fu->getStringFromFile(dst) != bundled)
		fu->writeStringToFile(bundled, dst);
	ax::network::HttpClient::getInstance()->setSSLVerification(dst);
}

bool AppDelegate::s_menuReady = false;
static bool s_webRelayoutPending = false;

bool AppDelegate::webTakePendingRelayout()
{
	if (!s_webRelayoutPending) return false;
	s_webRelayoutPending = false;
	if (auto view = Director::getInstance()->getRenderView()) setupDesignResolution(view);
	return true;
}

#ifdef __EMSCRIPTEN__
// web shell resize: rebuild the main menu at the new size (a running level stays letterboxed until it exits).
// Emscripten's GLFW only notices a devicePixelRatio change through a startup media query, so re-sync it on every resize.
EM_JS(void, od_sync_device_pixel_ratio_js, (), {
	if (typeof GLFW === 'undefined' || !GLFW.active) return;
	if (GLFW.scale !== GLFW.getDevicePixelRatio()) GLFW.onDevicePixelRatioChange();
});

// live part of a browser resize: scenes keep their layout, scaled to fit with bars; opendash_web_resize relays them out
void AppDelegate::applicationScreenSizeChanged(int, int)
{
	auto view = Director::getInstance()->getRenderView();
	if (view && s_layoutSize.width > 0 && s_layoutSize.height > 0)
		view->setDesignResolutionSize(s_layoutSize.width, s_layoutSize.height, ResolutionPolicy::SHOW_ALL);
}

// the resize ended at the size the game is already laid out for (the window went back): drop the letterbox, no rebuild
extern "C" EMSCRIPTEN_KEEPALIVE void opendash_web_resize_settled()
{
	auto view = Director::getInstance()->getRenderView();
	if (view && !PlayLayer::getInstance()) setupDesignResolution(view);
}

extern "C" EMSCRIPTEN_KEEPALIVE void opendash_web_resize(int w, int h)
{
	auto dir = Director::getInstance();
	auto view = dir->getRenderView();
	if (!view || w < 64 || h < 64) return;
	od_sync_device_pixel_ratio_js();
	const ax::Size keep = dir->getVisibleSize();
	view->setWindowSize((float)w, (float)h);
	if (PlayLayer::getInstance())
	{
		view->setDesignResolutionSize(keep.width, keep.height, ResolutionPolicy::SHOW_ALL);
		s_webRelayoutPending = true;
		return;
	}
	setupDesignResolution(view);
	dir->getEventDispatcher()->dispatchCustomEvent(RenderView::EVENT_WINDOW_RESIZED, nullptr);
	if (AppDelegate::s_menuReady) dir->replaceScene(MenuLayer::scene());
}
#endif

#ifdef _WIN32
// Game thread and Vulkan present worker on their own adjacent physical fast cores (core 0 skipped), as soft placement:
// ideal processor + affinity to the fast cores sharing its L3. AX_VK_WORKER_MASK.
static void odPinThreads()
{
	const OdPool::Placement& pl = OdPool::placement();
	if (!pl.cores.empty())
	{
		SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)pl.home);
		SetThreadIdealProcessor(GetCurrentThread(), OdPool::processorOf(pl.cores[1]));
	}
	if (!pl.cores.empty() && !odGetenv("AX_VK_WORKER_MASK"))
	{
		char hex[32];
		std::snprintf(hex, sizeof(hex), "%llx", pl.home);
		_putenv_s("AX_VK_WORKER_MASK", hex);
		std::snprintf(hex, sizeof(hex), "%lu", OdPool::processorOf(pl.cores[2]));
		_putenv_s("AX_VK_WORKER_IDEAL", hex);
	}
	// the render thread: same soft placement, ideal core 0
	if (!pl.cores.empty() && !odGetenv("AX_RENDER_THREAD_MASK"))
	{
		char hex[32];
		std::snprintf(hex, sizeof(hex), "%llx", pl.home);
		_putenv_s("AX_RENDER_THREAD_MASK", hex);
		std::snprintf(hex, sizeof(hex), "%lu", OdPool::processorOf(pl.cores[0]));
		_putenv_s("AX_RENDER_THREAD_IDEAL", hex);
	}
}
#endif


bool AppDelegate::applicationDidFinishLaunching()
{
#ifdef _WIN32
	odPinThreads();
#endif
	setupTLSVerification();
	odocc::install();   // (sheet opacity masks for the renderer's occlusion pre-pass - before any texture loads)
	// every vertical ScrollView takes the mouse wheel like GD's TableView, scaled by the Settings "Scroll" value
	ax::ui::ScrollView::s_gdWheelSensitivity = []() { return GameManager::getInstance()->_scrollSensitivity; };
#ifdef __EMSCRIPTEN__
	// the web page went hidden (tab switch / close): save settings + account, a close runs no shutdown code
	Director::getInstance()->getEventDispatcher()->addCustomEventListener(EVENT_COME_TO_BACKGROUND, [](ax::CustomEvent*) {
		GameManager::getInstance()->save();
	});
#endif


	auto director = Director::getInstance();
	auto glView = director->getRenderView();
	if (!glView)
	{
#ifdef AX_PLATFORM_PC
		// OPENDASH_WINSIZE=WxH (tools/k1: the printer's 5:3 screen) - default 1280x720
		float winW = 1280.f, winH = 720.f;
		if (const char* ws = odGetenv("OPENDASH_WINSIZE")) std::sscanf(ws, "%fx%f", &winW, &winH);
#ifdef __EMSCRIPTEN__
		// the web build fills the browser window (the shell's canvas is the whole page)
		winW = (float)EM_ASM_INT(return Math.max(320, window.innerWidth));
		winH = (float)EM_ASM_INT(return Math.max(200, window.innerHeight));
#endif
		glView = RenderView::createWithRect(
			"OpenDash", ax::Rect(0, 0, winW, winH), 1.f, true);
#else
		glView = RenderView::create("OpenDash");
#endif

		director->setRenderView(glView);
	}
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
	// automated runs (not OPENDASH_BENCH_FULLSCREEN): keep the window at the bottom of the z-order for the whole run
	if ((odGetenv("OPENDASH_BACKGROUND") || odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE") ||
		 odGetenv("OPENDASH_CAPTURE_DIR") || odGetenv("OPENDASH_SMOKE")) && !odGetenv("OPENDASH_BENCH_FULLSCREEN"))
	{
		if (HWND hwnd = glfwGetWin32Window(static_cast<RenderView*>(glView)->getWindow()))
		{
			auto sink = [hwnd](float) {
				::SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
			};
			sink(0.f);
			director->getScheduler()->schedule(sink, this, 0.1f, false, "odKeepWindowBehind");
		}
	}
#endif

	director->setStatsDisplay(false);   // the "Show FPS" overlay is switched on by LoadingLayer once the fonts are up

	// GameManager::updateCustomFPS: 60 fps unless "Unlock FPS" (gv 0116); the replay harness renders uncapped.
	if (odGetenv("OPENDASH_REPLAY_QUEUE") || odGetenv("OPENDASH_REPLAY"))
		director->setAnimationInterval(1.0f / applicationGetRefreshRate());
	else
		GameManager::getInstance()->updateCustomFPS();
	// OPENDASH_CAPTURE_DIR: the GD capture mod's virtual clock, 1/OPENDASH_CAPTURE_FPS s of game time per frame
	if (odGetenv("OPENDASH_CAPTURE_DIR"))
	{
		const char* fps = odGetenv("OPENDASH_CAPTURE_FPS");   // virtual frames per second (default 240)
		ax::g_axFixedDelta = 1.0f / (fps && atoi(fps) > 0 ? (float)atoi(fps) : 240.f);
		const char* sp = odGetenv("OPENDASH_CAPTURE_SPEED");
		ax::g_axFrameRepeat = sp && atoi(sp) > 0 ? atoi(sp) : 1;
		ax::g_axFrameRepeatStop = &VisualCapture::holdFrame;
		// music "on" for the game logic like the GD side (the OpenAL listener is muted)
		GameManager::getInstance()->_bgVolume = 1.f;
		GameManager::getInstance()->_sfxVolume = 1.f;
		director->setAnimationInterval(odGetenv("OPENDASH_CAPTURE_NOVSYNC") ? 1.0f / 100000.0f : 1.0f / 1000.0f);
	}
	// OPENDASH_BENCH_FIXEDDT=<n>: every frame advances exactly 1/n s (the same frames in every run)
	if (const char* f = odGetenv("OPENDASH_BENCH_FIXEDDT"); f && atof(f) > 0) ax::g_axFixedDelta = 1.0f / (float)atof(f);
	// OPENDASH_FPS=<n>: cap the render rate
	if (const char* f = odGetenv("OPENDASH_FPS")) director->setAnimationInterval(1.0f / std::max(1.f, (float)atof(f)));

	setupDesignResolution(glView);

	// the saved window mode (the test harnesses always keep the default 1280x720 window)
	const bool harness = odGetenv("OPENDASH_REPLAY_QUEUE") || odGetenv("OPENDASH_REPLAY") ||
						 odGetenv("OPENDASH_WINSIZE");
	if (odGetenv("OPENDASH_BENCH_FULLSCREEN"))
		applyWindowSettings();   // (borderless fullscreen in front even under the harness - see applyWindowSettings)
	else if (!harness)
	{
		auto gm = GameManager::getInstance();
		if (!gm->getGameVariable("0025") || gm->_resolutionKey >= 1)
			applyWindowSettings();
	}

	// F11 toggles fullscreen anywhere (flips gv 0025 like the Video Options "Fullscreen" toggle)
	auto f11 = EventListenerKeyboard::create();
	f11->onKeyPressed = [](KeyboardEvent* e) {
		const auto k = e->getKeyCode();
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
		const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
#else
		const bool alt = false;
#endif
		if (k != KeyboardEvent::KeyCode::KEY_F11 && !(alt && (k == KeyboardEvent::KeyCode::KEY_ENTER || k == KeyboardEvent::KeyCode::KEY_KP_ENTER)))
			return;
		auto gm = GameManager::getInstance();
		gm->toggleGameVariable("0025");
		gm->save();
		AppDelegate::applyWindowSettings();
	};
	director->getEventDispatcher()->addEventListenerWithFixedPriority(f11, 1);

	// OPENDASH_SIMCLICKS="sec:x,y;...": test clicks into the InputSystem at `sec` s, x/y in GD design units (bottom-left)
	if (const char* sc = odGetenv("OPENDASH_SIMCLICKS"))
	{
		std::string spec = sc;
		size_t start = 0;
		while (start < spec.size())
		{
			size_t end = spec.find(';', start);
			std::string item = spec.substr(start, end == std::string::npos ? std::string::npos : end - start);
			start = end == std::string::npos ? spec.size() : end + 1;
			float t = 0.f, x = 0.f, y = 0.f;
			if (std::sscanf(item.c_str(), "%f:%f,%f", &t, &x, &y) != 3)
				continue;
			director->getScheduler()->schedule([x, y](float) {
				auto view = Director::getInstance()->getRenderView();
				const Size frame = view->getFrameSize();
				const float unit = frame.height / 320.f;
				const Vec2 win{x * unit, frame.height - y * unit};
				PointerInputState st{.id = 0, .button = 0, .pressedButtons = 1u, .type = PointerType::Mouse};
				InputSystem::getInstance()->handlePointerMove(win, st);
				InputSystem::getInstance()->handlePointerDown(win, st);
				st.pressedButtons = 0;
				InputSystem::getInstance()->handlePointerUp(win, st);
			}, this, 0.f, 0, t, false, fmt::format("simclick_{}", (int)(t * 1000) ^ (int)(x * 7) ^ (int)(y * 13)));
		}
	}

	// ("Show FPS" comes up with the fonts, at the end of LoadingLayer)
	GameToolbox::log("APLICATION INIT");
	director->setContentScaleFactor(GameManager::getInstance()->contentScaleForQuality());
	ax::g_axSmoothFix = GameManager::getInstance()->getGameVariable("0023");   // GD Smooth Fix (default on)
	ax::g_axDrawDivide = GameManager::getInstance()->getGameVariable("9005");  // OpenDash Draw Divide (default off)
	if (const char* dd = odGetenv("OPENDASH_DRAWDIVIDE")) ax::g_axDrawDivide = dd[0] == '1';   // (tests: 1 on, 0 off)
	ax::g_axFastMenu = GameManager::getInstance()->getGameVariable("0168");    // Fast Menu (LoadingLayer::loadAssets :371010)

	GDMenu::installWebCursor();   // web only: pointer / text cursor over buttons and text boxes

	// GD AppDelegate::willSwitchToScene (gd-ida-decomp.cpp:76886): the achievement bar showing follows scene switches
	Director::s_odWillSwitchToScene = [](Scene* scene) { AchievementNotifier::sharedState()->willSwitchToScene(scene); };

	director->runWithScene(ResourcesLoadingLayer::scene());

	return true;
}

#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
// Fullscreen like the FullscreenFix mod: a borderless monitor-covering window on the SAME window (never exclusive
// mode or a new swapchain), so capture tools work and the toggle is instant. Leaving restores the old placement.
namespace fswin
{
	static bool s_fullscreen = false;
	static bool s_havePlacement = false;
	static WINDOWPLACEMENT s_placement{sizeof(WINDOWPLACEMENT)};
	static constexpr DWORD kWindowedStyle =
		WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_SYSMENU | WS_MINIMIZEBOX | WS_CAPTION | WS_MAXIMIZEBOX | WS_THICKFRAME;
	static constexpr DWORD kFrameStyle = WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_BORDER | WS_DLGFRAME;
	static constexpr DWORD kFrameExStyle = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE;

	static void enter(HWND hwnd)
	{
		LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
		if (!s_fullscreen && (style & WS_CAPTION) == WS_CAPTION)
		{
			s_placement.length = sizeof(WINDOWPLACEMENT);
			s_havePlacement = GetWindowPlacement(hwnd, &s_placement) != FALSE;
		}
		s_fullscreen = true;
		if (IsZoomed(hwnd) || IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
		MONITORINFO mi{sizeof(MONITORINFO)};
		if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) return;
		const RECT& r = mi.rcMonitor;
		SetWindowLongPtrW(hwnd, GWL_STYLE, (style & ~static_cast<LONG_PTR>(kFrameStyle)) | WS_POPUP | WS_VISIBLE);
		SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & ~static_cast<LONG_PTR>(kFrameExStyle));
		SetWindowPos(hwnd, HWND_NOTOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
					 SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
		SetForegroundWindow(hwnd);   // the taskbar only gets out of the way of the foreground window
	}

	static void leave(HWND hwnd, int clientW, int clientH)
	{
		LONG_PTR style = (GetWindowLongPtrW(hwnd, GWL_STYLE) & ~static_cast<LONG_PTR>(WS_POPUP)) | kWindowedStyle | WS_VISIBLE;
		SetWindowLongPtrW(hwnd, GWL_STYLE, style);
		LONG_PTR ex = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & ~static_cast<LONG_PTR>(WS_EX_TOPMOST)) | WS_EX_APPWINDOW;
		SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
		const bool was = s_fullscreen;
		s_fullscreen = false;
		if (was && s_havePlacement)
		{
			WINDOWPLACEMENT wp = s_placement;
			if (wp.showCmd == SW_SHOWMINIMIZED || wp.showCmd == SW_MINIMIZE) wp.showCmd = SW_SHOWNORMAL;
			SetWindowPlacement(hwnd, &wp);
			SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
			return;
		}
		MONITORINFO mi{sizeof(MONITORINFO)};
		GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
		const RECT& work = mi.rcWork;
		const int workW = work.right - work.left, workH = work.bottom - work.top;
		// a window as big as the monitor is not a window: keep the frame inside the work area
		RECT frame{0, 0, 0, 0};
		AdjustWindowRectEx(&frame, static_cast<DWORD>(style), FALSE, static_cast<DWORD>(ex));
		const int maxW = workW - (frame.right - frame.left), maxH = workH - (frame.bottom - frame.top);
		if (maxW > 0 && maxH > 0 && (clientW > maxW || clientH > maxH))
		{
			const double sc = std::min(double(maxW) / clientW, double(maxH) / clientH) * 0.9;
			clientW = (int)(clientW * sc);
			clientH = (int)(clientH * sc);
		}
		RECT rc{0, 0, clientW, clientH};
		AdjustWindowRectEx(&rc, static_cast<DWORD>(style), FALSE, static_cast<DWORD>(ex));
		const int w = rc.right - rc.left, h = rc.bottom - rc.top;
		SetWindowPos(hwnd, HWND_NOTOPMOST, work.left + (workW - w) / 2, work.top + std::max(0, (workH - h) / 2), w, h,
					 SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
	}
}
#endif

// OPENDASH_BENCH_FULLSCREEN: bring the game window to the foreground (a process from a background shell may not take it:
// tap Alt and attach to the foreground thread's input). Returns whether it is in front now.
bool AppDelegate::benchEnsureForeground()
{
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
	auto view = static_cast<RenderView*>(Director::getInstance()->getRenderView());
	HWND hwnd = view ? glfwGetWin32Window(view->getWindow()) : nullptr;
	if (!hwnd) return false;
	// minimise the process's log console, which would sit in front of the game
	if (HWND con = GetConsoleWindow(); con && !IsIconic(con)) ShowWindow(con, SW_MINIMIZE);
	if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
	if (GetForegroundWindow() == hwnd && !IsIconic(hwnd)) return true;
	keybd_event(VK_MENU, 0, 0, 0);
	keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
	HWND fg = GetForegroundWindow();
	const DWORD me = GetCurrentThreadId();
	const DWORD other = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
	const bool attach = other && other != me && AttachThreadInput(other, me, TRUE);
	ShowWindow(hwnd, SW_SHOW);
	// topmost for a moment, then back to a normal window at the top
	SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
	SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
	BringWindowToTop(hwnd);
	SetForegroundWindow(hwnd);
	SetActiveWindow(hwnd);
	SetFocus(hwnd);
	if (attach) AttachThreadInput(other, me, FALSE);
	return GetForegroundWindow() == hwnd && !IsIconic(hwnd);
#else
	return true;
#endif
}

void AppDelegate::applyWindowSettings()
{
#ifdef __EMSCRIPTEN__
	return;   // the web build: the browser owns the window (full page; its own fullscreen); GLFW has no monitors there
#endif
#ifdef AX_PLATFORM_PC
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
	// OPENDASH_BENCH_FULLSCREEN: a benchmark in borderless fullscreen, in front, even under the replay harness
	if (odGetenv("OPENDASH_BENCH_FULLSCREEN"))
	{
		auto view = static_cast<RenderView*>(Director::getInstance()->getRenderView());
		if (HWND hwnd = glfwGetWin32Window(view->getWindow()))
		{
			fswin::enter(hwnd);   // the same borderless fullscreen a player's "Fullscreen" gives
			benchEnsureForeground();
		}
		setupDesignResolution(view);   // (as the normal path below: the design size follows the monitor-sized window)
		return;
	}
#endif
	// automated runs: keep the plain windowed view behind the user's windows (the saved mode would pull it to the front)
	// (OPENDASH_BENCH_FULLSCREEN off Windows: the player's saved window mode - fullscreen at the desktop mode, as they play)
	if ((odGetenv("OPENDASH_BACKGROUND") || odGetenv("OPENDASH_REPLAY") || odGetenv("OPENDASH_REPLAY_QUEUE") ||
		 odGetenv("OPENDASH_CAPTURE_DIR") || odGetenv("OPENDASH_SMOKE")) && !odGetenv("OPENDASH_BENCH_FULLSCREEN"))
		return;
	auto gm = GameManager::getInstance();
	auto view = static_cast<RenderView*>(Director::getInstance()->getRenderView());
	GLFWwindow* win = view->getWindow();
	const bool fullscreen = !gm->getGameVariable("0025");
	const ax::Size windowed = gm->_resolutionKey >= 1 ? gm->resolutionForKey(gm->_resolutionKey) : ax::Size(1280.f, 720.f);
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
	// (gv 0170 "Borderless" is not read here: fullscreen is always the borderless kind)
	if (view->isFullscreen())   // an exclusive window (left by an older build)
		view->setWindowed((int)windowed.width, (int)windowed.height, false);
	if (HWND hwnd = glfwGetWin32Window(win))
	{
		if (fullscreen) fswin::enter(hwnd);
		else fswin::leave(hwnd, (int)windowed.width, (int)windowed.height);
	}
#else
	GLFWmonitor* monitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* mode = glfwGetVideoMode(monitor);
	int mx = 0, my = 0;
	glfwGetMonitorPos(monitor, &mx, &my);
	const bool borderless = gm->getGameVariable("0170");
	if (fullscreen && !borderless)
	{
		view->setFullscreen();   // exclusive, at the desktop mode
	}
	else
	{
		ax::Size size = fullscreen ? ax::Size((float)mode->width, (float)mode->height) : windowed;
		if (view->isFullscreen())
			view->setWindowed((int)size.width, (int)size.height, fullscreen);
		glfwSetWindowAttrib(win, GLFW_DECORATED, fullscreen ? GLFW_FALSE : GLFW_TRUE);
		const int x = fullscreen ? mx : mx + (mode->width - (int)size.width) / 2;
		const int y = fullscreen ? my : my + (mode->height - (int)size.height) / 2;
		glfwSetWindowMonitor(win, nullptr, x, y, (int)size.width, (int)size.height, GLFW_DONT_CARE);
	}
#endif
	setupDesignResolution(view);
#endif
}

// the window lost the foreground: stop drawing and silence the game
void AppDelegate::applicationDidEnterBackground()
{
	Director::getInstance()->stopAnimation();
#if defined(__EMSCRIPTEN__) || defined(AX_PLATFORM_MOBILE)
	// a hidden web page / suspended phone app may be killed without shutdown: save now
	// (Android 2.206 AppDelegate::applicationDidEnterBackground :77323 -> trySaveGame)
	GameManager::getInstance()->save();
#endif
	AudioEngine::pauseAll();
}

// back in front: draw again; the sound returns unless a level is paused (the pause menu resumes it)
void AppDelegate::applicationWillEnterForeground()
{
	Director::getInstance()->startAnimation();
	auto level = PlayLayer::getInstance();
	if (!level || !level->_isPaused)
		AudioEngine::resumeAll();
}

#include <cstdio>
#if defined(_WIN32)
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	include <windows.h>
#	include <psapi.h>
#endif
double odProcessPrivateMB()
{
#if defined(_WIN32)
	PROCESS_MEMORY_COUNTERS_EX pmc{};
	if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
		return static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
#elif defined(__ANDROID__) || defined(__linux__)
	if (FILE* f = std::fopen("/proc/self/statm", "r"))
	{
		long pages = 0, rss = 0;
		const int n = std::fscanf(f, "%ld %ld", &pages, &rss);
		std::fclose(f);
		if (n == 2) return static_cast<double>(rss) * 4096.0 / (1024.0 * 1024.0);
	}
#endif
	return -1.0;
}

#if defined(_WIN32)
// what this process can still commit: the point where an allocation fails
uint64_t odAvailableMemory()
{
	MEMORYSTATUSEX m{};
	m.dwLength = sizeof(m);
	return GlobalMemoryStatusEx(&m) ? m.ullAvailPageFile : UINT64_MAX;
}
#endif
#if defined(__EMSCRIPTEN__)
#include <emscripten/heap.h>
#include <malloc.h>
uint64_t odAvailableMemory()
{
	const uint64_t mx = emscripten_get_heap_max();
	const uint64_t used = (uint64_t)mallinfo().uordblks;
	return mx > used ? mx - used : 0;
}
#elif !defined(_WIN32)
#include <cstdio>
// (Android, Linux: what the kernel says can be had without swapping; the low-memory killer acts well before it runs out)
uint64_t odAvailableMemory()
{
	std::FILE* f = std::fopen("/proc/meminfo", "r");
	if (!f) return UINT64_MAX;
	char line[128];
	uint64_t kb = 0;
	while (std::fgets(line, sizeof(line), f))
		if (std::sscanf(line, "MemAvailable: %llu kB", (unsigned long long*)&kb) == 1) break;
	std::fclose(f);
	return kb ? kb * 1024 * 4 / 5 : UINT64_MAX;
}
#endif
