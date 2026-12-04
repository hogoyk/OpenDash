#pragma once

#include "axmol/platform/Application.h"

// The game's entry point on every platform: the render context, the window and design resolution, the first scene
// and the app's lifecycle events. Application is inherited privately so the Director is not reachable through it.
class AppDelegate : private ax::Application
{
public:
	AppDelegate() = default;
	~AppDelegate() override = default;

	void initContextAttrs() override;
	bool applicationDidFinishLaunching() override;
	void applicationDidEnterBackground() override;
	void applicationWillEnterForeground() override;
	int applicationGetRefreshRate();   // the primary monitor's Hz on desktop, 60 elsewhere

	// The window mode GD's Video Options store: fullscreen = !gv 0025, borderless = gv 0170, the
	// windowed size from GameManager::resolutionForKey(_resolutionKey). Re-fits the design resolution.
	static void applyWindowSettings();
	static bool benchEnsureForeground();   // OPENDASH_BENCH_FULLSCREEN: bring the window to the front; true = it is in front
	// web: a browser resize rebuilds menus at the new size; a running level stays letterboxed until it exits
	static AX_DLL bool s_menuReady;                 // the main menu has been shown once (loading is over)
	static bool webTakePendingRelayout();    // PlayLayer::exit: a resize happened during the level -> lay out now
#ifdef __EMSCRIPTEN__
	// the canvas changed size: the current layout is scaled to fit, letterboxed, until opendash_web_resize relays it out
	void applicationScreenSizeChanged(int newWidth, int newHeight) override;
#endif
};
