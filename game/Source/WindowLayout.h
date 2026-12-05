#pragma once

#include <functional>

namespace ax
{
	class Scene;
	class RenderViewCore;
}

// Window resizes: the running scene is scaled to fit until the size settles, then rebuilt (menus) or relaid out (levels).
// A popup or a paused level holds it until closed.
namespace WindowLayout
{
	// the 480 x 320 design fitted to the window: the height is fixed in a window at least as wide as 3:2, else the width
	void fit(ax::RenderViewCore* view);

	// the scene can be built again at another window size by make()
	ax::Scene* rebuildable(ax::Scene* scene, std::function<ax::Scene*()> make);

	void start();     // the per-frame watcher (once the director has its view)
	void resized();   // the window size changed: hold the running layout until it settles
	void settled();   // the shell says the resize is over (web): lay out now
}
