#pragma once
// Parts ported from the Geode SDK UI (https://github.com/geode-sdk/geode, Boost Software License 1.0).

#include <chrono>

#include "axmol/2d/ClippingRectangleNode.h"
#include "axmol/2d/Layer.h"

namespace ax
{
class PointerEvent;
}

namespace widgets
{

// GenericContentLayer: GD's CCContentLayer whose setPosition pins a list shorter than the view
// to its top and hides the children outside the view
class GenericContentLayer : public ax::LayerColor
{
public:
	static GenericContentLayer* create(float width, float height);
	void setPosition(const ax::Vec2& pos) override;
	void setPosition(float x, float y) override;
};

// GD CCScrollLayerExt (gd-ida-decomp.cpp:37222) with a ScrollLayer on top: vertical, content cut to the view. The touch
// delegate does not swallow; OpenDash's menus forward their press / drag / release here (see GDMenu).
class ScrollLayer : public ax::ClippingRectangleNode
{
public:
	// ScrollLayer::create(size, scrollWheelEnabled = true, vertical = true)
	static ScrollLayer* create(const ax::Vec2& size, bool scrollWheelEnabled = true, bool vertical = true);

	void setContentSize(const ax::Vec2& size) override;

	// CCScrollLayerExt::getMinY / getMaxY (+372 peek limit 0, +376 max 0)
	float getMinY() const;
	float getMaxY() const { return m_maxY; }
	void scrollLayer(float y);
	void moveToTop();
	void scrollToTop();
	void constraintContent();

	// the forwarded touch of a menu inside the list (GDMenu), and the list's own
	bool touchBegan(ax::PointerEvent* e);
	void touchMoved(ax::PointerEvent* e);
	void touchEnded(ax::PointerEvent* e);
	void touchCancelled(ax::PointerEvent* e);

	GenericContentLayer* m_contentLayer = nullptr;
	bool m_disableVertical = false;     // +368
	bool m_disableHorizontal = true;    // +367
	bool m_disableMovement = false;     // +369
	bool m_scrollWheelEnabled = true;

protected:
	bool init(const ax::Vec2& size, bool scrollWheelEnabled, bool vertical);
	void doConstraintContent(bool instant);
	void scrollingEnd();
	bool isTopmost() const;

	float m_peekLimitTop = 0.f;       // +372
	float m_maxY = 0.f;               // +376
	float m_scrollLimitTop = 50.f;    // +380
	float m_scrollLimitBottom = 50.f; // +384
	bool m_touchDown = false;         // +344
	bool m_notAtEndOfScroll = false;  // +345
	int m_touchId = -1;               // +316
	ax::Vec2 m_touchLastPos;          // +320
	ax::Vec2 m_touchStartPos;         // +328
	std::chrono::steady_clock::time_point m_touchTime;   // +336
};

}  // namespace widgets
