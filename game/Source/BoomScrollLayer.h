#pragma once

#include <vector>

#include "axmol/2d/Layer.h"
#include "axmol/base/RefPtr.h"
#include "BoomScrollTouchTarget.h"

class BoomScrollLayer;
class GJGameLevel;
namespace ax
{
	class Menu;
	class Sprite;
	class SpriteBatchNode;
	class PointerEvent;
}

// GD BoomScrollLayerDelegate (all four default to nothing)
class BoomScrollLayerDelegate
{
public:
	virtual ~BoomScrollLayerDelegate() = default;
	virtual void scrollLayerScrollingStarted(BoomScrollLayer*) {}
	virtual void scrollLayerScrolledToPage(BoomScrollLayer*, int) {}
	virtual void scrollLayerMoved(ax::Vec2) {}
	virtual void scrollLayerWillScrollToPage(BoomScrollLayer*, int) {}
};

// GD DynamicScrollDelegate: a looped dynamic scroll layer re-uses its few page layers and asks the
// delegate to fill a page with the object (here a GJGameLevel) of the page number it now shows.
class DynamicScrollDelegate
{
public:
	virtual ~DynamicScrollDelegate() = default;
	virtual void updatePageWithObject(ax::Node* page, GJGameLevel* object) = 0;
};

// GD ExtendedLayer (gd-ida-decomp.cpp:27567): a CCLayer whose setPosition tells its delegate
// (BoomScrollLayerDelegate::scrollLayerMoved) on every move, including every step of a move action.
class ExtendedLayer : public ax::Layer
{
public:
	static ExtendedLayer* create();
	using ax::Node::setPosition;
	void setPosition(float x, float y) override;
	BoomScrollLayerDelegate* _delegate = nullptr;
};

// GD BoomScrollLayer (gd-ida-decomp.cpp:27342): pages on an ExtendedLayer, a release eases to the nearest page. axmol v3 lets one listener capture a pointer,
// so the catcher node takes every press and hands it to the menus / BoomScrollTouchTargets under touchRoot (topmost first), cancelling once a drag passes 40 px.
class BoomScrollLayer : public ax::Layer
{
public:
	static BoomScrollLayer* create(const std::vector<ax::Layer*>& pages, int offset, bool looped);
	static BoomScrollLayer* create(const std::vector<ax::Layer*>& pages, int offset, bool looped,
								   const std::vector<GJGameLevel*>& dynamicObjects, DynamicScrollDelegate* delegate);

	bool init(const std::vector<ax::Layer*>& pages, int offset, bool looped,
			  const std::vector<GJGameLevel*>& dynamicObjects, DynamicScrollDelegate* delegate);

	// The node whose subtree's menus receive the presses the scroll layer passes on; the catcher is
	// added to it at zOrder (by default the scroll layer itself at z 1000).
	void setTouchRoot(ax::Node* root, int zOrder);

	ax::Layer* getPage(int page);
	int getTotalPages();
	int getRelativePageForNum(int page);
	ax::Vec2 getRelativePosForPage(int page);
	ax::Vec2 positionForPageWithNumber(int page);
	int pageNumberForPosition(ax::Vec2 position);
	void updatePages();
	void repositionPagesLooped();
	void setupDynamicScrolling(const std::vector<GJGameLevel*>& dynamicObjects, DynamicScrollDelegate* delegate);
	void instantMoveToPage(int page);
	void moveToPage(int page);
	void moveToPageEnded();
	void selectPage(int page);
	void quickUpdate();
	void updateDots(float dt);
	void setPagesIndicatorPosition(ax::Vec2 pos);
	void togglePageIndicators(bool visible);
	void setDotScale(float scale);

	void onExit() override;
	// CCLayer::setTouchEnabled: off = new presses are ignored
	void setTouchEnabled(bool on) { _touchDisabled = !on; }
	bool _touchDisabled = false;

	ExtendedLayer* _extendedLayer = nullptr;
	std::vector<ax::Sprite*> _dots;                       // +316
	int _slowPage = 0;                                    // +320
	float _touchX = 0.f;                                  // +324
	float _touchQuotient = 0.f;                           // +328 release speed (px/s)
	bool _looped = false;                                 // +332
	DynamicScrollDelegate* _dynamicDelegate = nullptr;    // +336
	std::vector<GJGameLevel*> _dynamicObjects;            // +340
	bool _dynamic = false;                                // +344
	int _touchType = 0;                                   // +348 (1 = sliding)
	bool _ignoreTouchCancel = false;                      // +352
	bool _hasTouch = false;                               // +356 m_touch
	intptr_t _touchID = 0;
	ax::Vector<ax::Layer*> _pages;                        // +360
	double _touchTime = 0.0;                              // +368
	ax::Vec2 _position;                                   // +376 target of the running move
	ax::Rect _rect;                                       // +388 touch area (0, 0, W, H)
	float _minSpeed = 0.3f;                               // +404 swipe speed that changes page with 1/4 the distance
	float _fastSpeed = 0.6f;                              // +408 above: 0.4 s ease
	float _slowSpeed = 0.4f;                              // +412 at or below: 0.8 s ease (else 0.6 s)
	float _durationScale = 0.f;                           // +416
	BoomScrollLayerDelegate* _delegate = nullptr;         // +420
	bool _pageMoving = false;                             // +424
	bool _pagesInvisible = false;                         // +425 neighbours hidden
	float _minimumTouchLengthToSlide = 40.f;              // +428
	float _minimumTouchLengthToChangePage = 100.f;        // +432
	float _width = 0.f;                                   // +436 edge resistance width
	bool _cancelAndStealTouch = true;                     // +440
	bool _dotsVisible = true;                             // +441
	ax::Vec2 _dotPosition;                                // +444
	int _page = 0;                                        // +460
	float _pageOffset = 0.f;                              // +464

private:
	bool onPointerDown(ax::PointerEvent* e);
	void onPointerMove(ax::PointerEvent* e);
	void onPointerUp(ax::PointerEvent* e);
	void onPointerCancel(ax::PointerEvent* e);
	void cancelAndStealTouch(ax::PointerEvent* e);
	static double touchTime();

	ax::SpriteBatchNode* _dotBatch = nullptr;
	ax::Node* _touchRoot = nullptr;
	ax::Node* _catcher = nullptr;
	ax::RefPtr<ax::Menu> _childMenu;   // the menu the current press was handed to
};
