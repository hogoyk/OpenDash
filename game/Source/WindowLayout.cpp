#include "WindowLayout.h"

#include "LevelEditorLayer.h"
#include "LoadingCircle.h"
#include "PlayLayer.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "axmol/platform/RenderView.h"

#include <algorithm>
#include <chrono>
#include <vector>
#include <cmath>

USING_NS_AX;

namespace
{
	constexpr float kDesignWidth = 480.f, kDesignHeight = 320.f;
	constexpr double kSettleSeconds = 0.15;   // no size change for this long = the resize is over

	// what a scene was laid out for, and how to build it again (the scene's user object)
	struct LayoutTag : public ax::Object
	{
		Vec2 layout;
		std::function<Scene*()> make;
		std::vector<const Node*> own;   // the scene's children when it was built (identity only)
	};

	using Clock = std::chrono::steady_clock;
	Clock::time_point s_lastResize{};
	bool s_resizing = false;

#ifdef __EMSCRIPTEN__
	constexpr bool kShellSettles = true;   // the page debounces (and skips the on-screen keyboard) and calls settled()
#else
	constexpr bool kShellSettles = false;
#endif

	// the design size fit() gives the current surface (RenderViewCore::updateDesignResolution's arithmetic)
	Vec2 fitSize(RenderViewCore* view)
	{
		const Vec2 r = view->getRenderSize();
		if (r.x <= 0.f || r.y <= 0.f) return view->getDesignResolutionSize();
		if (r.y / kDesignHeight <= r.x / kDesignWidth) return Vec2(std::ceil(r.x / (r.y / kDesignHeight)), kDesignHeight);
		return Vec2(kDesignWidth, std::ceil(r.y / (r.x / kDesignWidth)));
	}

	LayoutTag* tagOf(Scene* scene)
	{
		auto tag = dynamic_cast<LayoutTag*>(scene->getUserObject());
		if (!tag)
		{
			// first seen: built for the design size that is set now
			tag = new LayoutTag();
			tag->layout = Director::getInstance()->getRenderView()->getDesignResolutionSize();
			for (auto* child : scene->getChildren()) tag->own.push_back(child);
			scene->setUserObject(tag);
			tag->release();
		}
		return tag;
	}

	// a popup, drop-down or end screen added over the scene after it was built
	bool popupOpen(Scene* scene, const LayoutTag* tag)
	{
		for (auto* child : scene->getChildren())
			if (dynamic_cast<Layer*>(child) && !dynamic_cast<LoadingCircle*>(child) && child->isVisible() &&
				std::find(tag->own.begin(), tag->own.end(), child) == tag->own.end())
				return true;
		return false;
	}

	PlayLayer* levelOf(Scene* scene)
	{
		for (auto* child : scene->getChildren())
			if (auto pl = dynamic_cast<PlayLayer*>(child)) return pl;
		return nullptr;
	}

	// the running layout, scaled to fit the window (bars where the aspect differs)
	void hold(RenderViewCore* view, const Vec2& layout)
	{
		if (view->getResolutionPolicy() == ResolutionPolicy::SHOW_ALL && view->getDesignResolutionSize().equals(layout)) return;
		view->setDesignResolutionSize(layout.x, layout.y, ResolutionPolicy::SHOW_ALL);
	}

	void tick(float)
	{
		auto dir = Director::getInstance();
		auto view = dir->getRenderView();
		Scene* running = dir->getRunningScene();
		if (!view || !running || dynamic_cast<TransitionScene*>(running)) return;
		LayoutTag* tag = tagOf(running);

		if (s_resizing && !kShellSettles &&
			std::chrono::duration<double>(Clock::now() - s_lastResize).count() >= kSettleSeconds)
			s_resizing = false;
		if (s_resizing)
		{
			hold(view, tag->layout);
			return;
		}

		const Vec2 want = fitSize(view);
		if (tag->layout.equals(want))
		{
			if (view->getResolutionPolicy() == ResolutionPolicy::SHOW_ALL) WindowLayout::fit(view);
			return;
		}

		// laid out for another size
		PlayLayer* level = levelOf(running);
		const bool editor = level && dynamic_cast<LevelEditorLayer*>(level);
		const bool blocked = popupOpen(running, tag) || (level && level->_isPaused);
		if (level && !editor && !blocked)
		{
			WindowLayout::fit(view);
			tag->layout = view->getDesignResolutionSize();
			level->relayoutForWindow();
			return;
		}
		if (tag->make && !level && !blocked)
		{
			WindowLayout::fit(view);
			if (Scene* next = tag->make())
			{
				dir->replaceScene(next);
				return;
			}
		}
		hold(view, tag->layout);
	}
}

void WindowLayout::fit(RenderViewCore* view)
{
	const Vec2 r = view->getRenderSize();
	const Vec2 w = r.x > 0.f && r.y > 0.f ? r : view->getWindowSize();
	const bool wide = w.y / kDesignHeight <= w.x / kDesignWidth;
	view->setDesignResolutionSize(kDesignWidth, kDesignHeight, wide ? ResolutionPolicy::FIXED_HEIGHT : ResolutionPolicy::FIXED_WIDTH);
}

Scene* WindowLayout::rebuildable(Scene* scene, std::function<Scene*()> make)
{
	if (scene) tagOf(scene)->make = std::move(make);
	return scene;
}

void WindowLayout::start()
{
	static int key;
	Director::getInstance()->getScheduler()->schedule(tick, &key, 0.f, false, "odWindowLayout");
}

void WindowLayout::resized()
{
	s_resizing = true;
	s_lastResize = Clock::now();
	// (called while the view applies the new surface: hold the running layout for that very update)
	auto dir = Director::getInstance();
	Scene* running = dir->getRunningScene();
	if (auto view = dir->getRenderView(); view && running)
	{
		const Vec2 layout = dynamic_cast<TransitionScene*>(running) ? view->getDesignResolutionSize() : tagOf(running)->layout;
		view->setDesignResolutionSize(layout.x, layout.y, ResolutionPolicy::SHOW_ALL);
	}
}

void WindowLayout::settled()
{
	s_resizing = false;
}
