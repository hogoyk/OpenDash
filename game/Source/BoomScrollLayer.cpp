#include "BoomScrollLayer.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "GDMenu.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Menu.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteBatchNode.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"

USING_NS_AX;

// the tag of the page-move action (moveToPage :28264, stopActionByTag(2) everywhere)
static constexpr int kMoveActionTag = 2;

// ExtendedLayer::setPosition (gd-ida-decomp.cpp:27567-27580): CCNode::setPosition, then delegate->scrollLayerMoved(position)
// (vtable +8), even when the position did not change.
ExtendedLayer* ExtendedLayer::create()
{
	auto ret = new (std::nothrow) ExtendedLayer();
	if (ret && ret->ax::Node::init())
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

void ExtendedLayer::setPosition(float x, float y)
{
	Node::setPosition(x, y);
	if (_delegate)
		_delegate->scrollLayerMoved(Vec2(x, y));
}

// ---------------------------------------------------------------------------------------------------
BoomScrollLayer* BoomScrollLayer::create(const std::vector<ax::Layer*>& pages, int offset, bool looped)
{
	return create(pages, offset, looped, {}, nullptr);
}

// BoomScrollLayer::create (:29019-29093): every field zeroed, then init
BoomScrollLayer* BoomScrollLayer::create(const std::vector<ax::Layer*>& pages, int offset, bool looped,
										 const std::vector<GJGameLevel*>& dynamicObjects, DynamicScrollDelegate* delegate)
{
	auto ret = new (std::nothrow) BoomScrollLayer();
	if (ret && ret->init(pages, offset, looped, dynamicObjects, delegate))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// BoomScrollLayer::init (:28900-29017)
bool BoomScrollLayer::init(const std::vector<ax::Layer*>& pages, int offset, bool looped,
						   const std::vector<GJGameLevel*>& dynamicObjects, DynamicScrollDelegate* delegate)
{
	if (!ax::Node::init())
		return false;

	const Vec2 win = Director::getInstance()->getCanvasSize();
	setContentSize(win);

	_extendedLayer = ExtendedLayer::create();
	addChild(_extendedLayer);

	// touch enabled (vtable +492), m_cancelAndStealTouch, slide 40 / page change 100 px
	_cancelAndStealTouch = true;
	_minimumTouchLengthToSlide = 40.f;
	_minimumTouchLengthToChangePage = 100.f;
	_dotsVisible = true;
	_width = win.width;
	setPagesIndicatorPosition(Vec2(getContentSize().width * 0.5f, 60.f));
	// +452 / +456 page colours (255,255,255,255) / (150,150,150,255) are set but updateDots uses
	// its own white / (125,125,125)
	_rect = Rect(0.f, 0.f, win.width, win.height);
	_page = 0;
	for (auto p : pages)
		_pages.pushBack(p);
	_minSpeed = 0.3f;
	_pageOffset = (float)offset;
	_slowSpeed = 0.4f;
	_fastSpeed = 0.6f;

	_dotBatch = SpriteBatchNode::create(GameToolbox::getTextureString("smallDot.png"), 29);
	addChild(_dotBatch, 5);

	updatePages();
	_looped = looped;
	if (looped)
		repositionPagesLooped();
	if (delegate)
		setupDynamicScrolling(dynamicObjects, delegate);

	const int total = getTotalPages();
	for (int i = 0; i < total; i++)
	{
		auto dot = Sprite::createWithTexture(_dotBatch->getTexture());
		_dotBatch->addChild(dot);
		_dots.push_back(dot);
	}
	schedule(AX_SCHEDULE_SELECTOR(BoomScrollLayer::updateDots), 0.1f);

	setTouchRoot(this, 1000);
	return true;
}

// ---------------------------------------------------------------------------------------------------
// BoomScrollLayer::getTotalPages (:27627): the dynamic objects when dynamic, else the page layers
int BoomScrollLayer::getTotalPages()
{
	return _dynamic ? (int)_dynamicObjects.size() : (int)_pages.size();
}

// BoomScrollLayer::getPage (:27649): looped dynamic pages wrap around the page layers
Layer* BoomScrollLayer::getPage(int page)
{
	if (_pages.empty())
		return nullptr;
	if (_dynamic)
	{
		const int n = (int)_pages.size();
		if (page <= 0)
		{
			while (page < 0)
				page += n;
		}
		else
			page %= n;
	}
	if (page < 0 || page >= (int)_pages.size())
		return nullptr;
	return _pages.at(page);
}

// BoomScrollLayer::getRelativePageForNum (:27832)
int BoomScrollLayer::getRelativePageForNum(int page)
{
	const int total = getTotalPages();
	if (total <= 0)
		return 0;
	if (page > 0)
		return page % total;
	while (page < 0)
		page += total;
	return page;
}

// BoomScrollLayer::getRelativePosForPage (:27995): (page * (W - offset), 0)
Vec2 BoomScrollLayer::getRelativePosForPage(int page)
{
	return Vec2((float)page * (getContentSize().width - _pageOffset), 0.f);
}

// BoomScrollLayer::positionForPageWithNumber (:27809): (-page * (W - offset), 0)
Vec2 BoomScrollLayer::positionForPageWithNumber(int page)
{
	return Vec2((float)-page * (getContentSize().width - _pageOffset), 0.f);
}

// BoomScrollLayer::pageNumberForPosition (:27775): reads the ExtendedLayer's CURRENT position (the
// argument is unused in the binary), rounds -x / (W - offset) to the nearest page; clamped unless looped.
int BoomScrollLayer::pageNumberForPosition(Vec2 /*position*/)
{
	const float x = _extendedLayer->getPositionX();
	const float v3 = -x / (getContentSize().width - _pageOffset);
	int v4 = (int)std::ceil(v3);
	if ((float)v4 - v3 >= 0.5f)
		--v4;
	if (!_looped)
	{
		v4 = std::max(v4, 0);
		if (getTotalPages() - 1 <= v4)
			return getTotalPages() - 1;
	}
	return v4;
}

// BoomScrollLayer::updatePages (:27691): every page layer anchored (0,0), win-sized, at i * (W - offset)
void BoomScrollLayer::updatePages()
{
	const Vec2 win = Director::getInstance()->getCanvasSize();
	for (int i = 0; i < (int)_pages.size(); i++)
	{
		auto page = _pages.at(i);
		page->setAnchorPoint(Vec2(0.f, 0.f));
		page->setContentSize(win);
		page->setPosition((float)i * (getContentSize().width - _pageOffset), 0.f);
		if (!page->getParent())
			_extendedLayer->addChild(page);
	}
}

// BoomScrollLayer::repositionPagesLooped (:28116-28223)
void BoomScrollLayer::repositionPagesLooped()
{
	const int cur = getRelativePageForNum(_page);
	const int prevRel = getRelativePageForNum(_page - 1);
	const int nextRel = getRelativePageForNum(_page + 1);
	int prevIdx = prevRel, nextIdx = nextRel;
	if (_dynamic)
	{
		if (auto p = getPage(_page))
			p->setPosition(getRelativePosForPage(_page));
		prevIdx = _page - 1;
		nextIdx = _page + 1;
	}
	Layer* prev = getPage(prevIdx);
	if (prev)
		prev->setPosition(getRelativePosForPage(_page - 1));
	Layer* next = getPage(nextIdx);
	if (next)
		next->setPosition(getRelativePosForPage(_page + 1));

	for (auto p : _pages)
		p->setVisible(false);

	Layer* current;
	if (_dynamic)
	{
		current = getPage(_page);
		prev = getPage(_page - 1);
		next = getPage(_page + 1);
		if (_dynamicDelegate)
		{
			_dynamicDelegate->updatePageWithObject(current, _dynamicObjects.at(cur));
			_dynamicDelegate->updatePageWithObject(prev, _dynamicObjects.at(prevRel));
			_dynamicDelegate->updatePageWithObject(next, _dynamicObjects.at(nextRel));
		}
	}
	else
	{
		current = getPage(cur);
		prev = getPage(prevIdx);
		next = getPage(nextIdx);
	}
	if (current) current->setVisible(true);
	if (prev) prev->setVisible(!_pagesInvisible);
	if (next) next->setVisible(!_pagesInvisible);
}

// BoomScrollLayer::setupDynamicScrolling (:28018-28114)
void BoomScrollLayer::setupDynamicScrolling(const std::vector<GJGameLevel*>& dynamicObjects, DynamicScrollDelegate* delegate)
{
	_dynamicDelegate = delegate;
	_dynamicObjects = dynamicObjects;
	_dynamic = true;
	if (_pages.size() < 2 || _dynamicObjects.size() < 2)
	{
		_dynamic = false;
		_looped = false;
		return;
	}
	_pages.back()->setPosition(getRelativePosForPage(-1));
	_pages.at(0)->setPosition(getRelativePosForPage(0));
	_pages.at(1)->setPosition(getRelativePosForPage(1));
	_dynamicDelegate->updatePageWithObject(_pages.back(), _dynamicObjects.back());
	_dynamicDelegate->updatePageWithObject(_pages.at(0), _dynamicObjects.at(0));
	_dynamicDelegate->updatePageWithObject(_pages.at(1), _dynamicObjects.at(1));
	if (_dynamicObjects.size() <= 2)
	{
		_dynamic = false;
		_looped = false;
		while (_pages.size() > _dynamicObjects.size())
		{
			auto last = _pages.back();
			_pages.popBack();
			last->removeFromParent();
		}
	}
}

// BoomScrollLayer::instantMoveToPage (:28225-28262)
void BoomScrollLayer::instantMoveToPage(int page)
{
	if (!_looped && (page < 0 || page >= getTotalPages()))
		return;
	_extendedLayer->stopActionByTag(kMoveActionTag);
	_pageMoving = false;
	_extendedLayer->setPosition(positionForPageWithNumber(page));
	_page = page;
	if (_looped)
		repositionPagesLooped();
	moveToPageEnded();
}

// BoomScrollLayer::moveToPage (:28264-28347): EaseElasticOut(MoveTo(d * 1.2), 0.5) then moveToPageEnded,
// d = 0.4 above the fast speed, 0.8 at or below the slow speed, else 0.6 (speed = last release, reset 0).
void BoomScrollLayer::moveToPage(int page)
{
	if (!_looped && (page < 0 || page >= getTotalPages()))
		return;
	_pageMoving = true;
	_position = positionForPageWithNumber(page);
	_extendedLayer->stopActionByTag(kMoveActionTag);
	const float v5 = _touchQuotient;
	float v9;
	if (v5 > _fastSpeed)
		v9 = 0.4f;
	else
		v9 = v5 <= _slowSpeed ? 0.8f : 0.6f;
	_touchQuotient = 0.f;
	float v10 = v9 * 1.2f;
	if (_durationScale > 0.f)
		v10 *= _durationScale;
	auto seq = Sequence::create(EaseElasticOut::create(MoveTo::create(v10, _position), 0.5f),
								CallFunc::create([this]() { moveToPageEnded(); }), nullptr);
	seq->setTag(kMoveActionTag);
	_extendedLayer->runAction(seq);
	_page = page;
	if (_delegate)
		_delegate->scrollLayerWillScrollToPage(this, page);
	if (_looped)
		repositionPagesLooped();
}

// BoomScrollLayer::moveToPageEnded (:27956-27993)
void BoomScrollLayer::moveToPageEnded()
{
	if (_slowPage != _page && _delegate)
		_delegate->scrollLayerScrolledToPage(this, _page);
	_extendedLayer->stopActionByTag(kMoveActionTag);
	const int page = pageNumberForPosition(_extendedLayer->getPosition());
	_page = page;
	_slowPage = page;
	updateDots(0.f);
}

// BoomScrollLayer::selectPage (:28451-28489)
void BoomScrollLayer::selectPage(int page)
{
	if (page < 0 || page >= getTotalPages())
		return;
	_extendedLayer->setPosition(positionForPageWithNumber(page));
	const int old = _page;
	_page = page;
	_slowPage = old;
}

// BoomScrollLayer::quickUpdate (:28534-28566): finish a running page move at once
void BoomScrollLayer::quickUpdate()
{
	if (!_pageMoving)
		return;
	_pageMoving = false;
	_extendedLayer->stopActionByTag(kMoveActionTag);
	_extendedLayer->setPosition(_position);
	moveToPageEnded();
}

// BoomScrollLayer::updateDots (:27858-27934): dots 16 apart centred on the indicator position, the
// current page white, the rest (125,125,125)
void BoomScrollLayer::updateDots(float)
{
	if (_dots.empty() && !_dotBatch)
		return;
	const int total = getTotalPages();
	const float y = _dotPosition.y;
	int page = pageNumberForPosition(_extendedLayer->getPosition());
	if (_looped)
		page = getRelativePageForNum(page);
	for (int i = 0; i < total; i++)
	{
		if (i >= (int)_dots.size())
			continue;
		auto dot = _dots[i];
		dot->setPosition(_dotPosition.x + ((float)i - ((float)total - 1.f) * 0.5f) * 16.f, y);
		if (i == page)
			dot->setColor(Color32(255, 255, 255, dot->getOpacity()));
		else
			dot->setColor(Color32(125, 125, 125, dot->getOpacity()));
		dot->setVisible(_dotsVisible);
	}
}

// BoomScrollLayer::setPagesIndicatorPosition (:27936)
void BoomScrollLayer::setPagesIndicatorPosition(Vec2 pos)
{
	_dotPosition = pos;
	updateDots(0.f);
}

// BoomScrollLayer::togglePageIndicators (:27740)
void BoomScrollLayer::togglePageIndicators(bool visible)
{
	for (auto d : _dots)
		d->setVisible(visible);
}

// BoomScrollLayer::setDotScale (:27596)
void BoomScrollLayer::setDotScale(float scale)
{
	for (auto d : _dots)
		d->setScale(scale);
}

// ---------------------------------------------------------------------------------------------------
// touches

double BoomScrollLayer::touchTime()
{
	// PC sub_3cf30: _ftime64 -> seconds with millisecond resolution
	using namespace std::chrono;
	const auto ms = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
	return (double)ms / 1000.0;
}

void BoomScrollLayer::setTouchRoot(Node* root, int zOrder)
{
	if (_catcher)
	{
		_eventDispatcher->removeEventListenersForTarget(_catcher);
		_catcher->removeFromParent();
		_catcher = nullptr;
	}
	_touchRoot = root;
	_catcher = Node::create();
	root->addChild(_catcher, zOrder);

	auto listener = PointerEventListener::create();
	listener->onPointerHitTest = [](PointerEvent*, const Camera*, Vec3*) { return true; };
	listener->onPointerDown = [this](PointerEvent* e) { return onPointerDown(e); };
	listener->onPointerMove = [this](PointerEvent* e) { onPointerMove(e); };
	listener->onPointerUp = [this](PointerEvent* e) { onPointerUp(e); };
	listener->onPointerCancel = [this](PointerEvent* e) { onPointerCancel(e); };
	_eventDispatcher->addEventListenerWithSceneGraphPriority(listener, _catcher);
}

// The touch handlers under the touch root in the order the touch dispatcher would offer them a press:
// menus (priority -128) topmost first, then the page touch targets (priority 0).
static void collectHandlers(Node* node, Node* skip, std::vector<Node*>& out)
{
	if (node == skip || !node->isVisible())
		return;
	auto children = node->getChildren();   // copy, visit order = (localZ, arrival)
	std::stable_sort(children.begin(), children.end(),
					 [](Node* a, Node* b) { return a->getLocalZOrder() < b->getLocalZOrder(); });
	size_t i = 0;
	for (; i < children.size() && children.at(i)->getLocalZOrder() < 0; i++)
		collectHandlers(children.at(i), skip, out);
	out.push_back(node);
	for (; i < children.size(); i++)
		collectHandlers(children.at(i), skip, out);
}

// BoomScrollLayer::ccTouchBegan (:27493-27540): a press inside m_rect starts tracking (one touch)
bool BoomScrollLayer::onPointerDown(PointerEvent* e)
{
	if (!e->isPrimaryPressed())
		return false;
	const Vec2 loc = GDMenu::pointerToWorld(e);
	if (_touchDisabled || !_rect.containsPoint(loc) || _hasTouch || !isRunning())
		return false;
	for (Node* n = this; n; n = n->getParent())
		if (!n->isVisible())
			return false;

	_hasTouch = true;
	_touchID = e->getPointerId();
	_touchTime = touchTime();
	_touchType = 0;
	_touchX = loc.x;

	// hand the press on (the handlers below the scroll layer keep receiving it until a slide steals it)
	std::vector<Node*> nodes;
	collectHandlers(_touchRoot ? _touchRoot : this, _catcher, nodes);
	_childMenu = nullptr;
	for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)
	{
		auto menu = dynamic_cast<Menu*>(*it);
		if (!menu || !menu->isEnabled())
			continue;
		if (menu->onPointerHitTest(e, e->getCamera(), nullptr) && menu->onPointerDown(e))
		{
			_childMenu = menu;
			break;
		}
	}
	if (!_childMenu)
		for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)
			if (auto target = dynamic_cast<BoomScrollTouchTarget*>(*it))
				if (target->scrollTouchBegan(loc))
					break;
	return true;
}

// BoomScrollLayer::cancelAndStoleTouch (:28720-28751): cancel the press for every other handler
void BoomScrollLayer::cancelAndStealTouch(PointerEvent* e)
{
	_ignoreTouchCancel = true;
	if (_childMenu)
	{
		RefPtr<Menu> m = _childMenu;
		_childMenu = nullptr;
		m->onPointerCancel(e);
	}
	_ignoreTouchCancel = false;
}

// BoomScrollLayer::ccTouchMoved (:28753-28836)
void BoomScrollLayer::onPointerMove(PointerEvent* e)
{
	if (!_hasTouch || e->getPointerId() != _touchID)
		return;
	const Vec2 loc = GDMenu::pointerToWorld(e);
	if (_touchType != 1 && std::fabs(loc.x - _touchX) >= _minimumTouchLengthToSlide)
	{
		_extendedLayer->stopActionByTag(kMoveActionTag);
		_pageMoving = false;
		_touchType = 1;
		_touchX = loc.x;
		if (_cancelAndStealTouch)
			cancelAndStealTouch(e);
		if (_delegate)
			_delegate->scrollLayerScrollingStarted(this);
	}
	if (_touchType == 1)
	{
		const float v8 = (float)-_page;
		const float v10 = loc.x + v8 * (getContentSize().width - _pageOffset) - _touchX;
		const int v11 = pageNumberForPosition(Vec2(v10, 0.f));
		const float v13 = v10 - positionForPageWithNumber(v11).x;
		float v14 = 0.f;
		if ((v11 == 0 && v13 > 0.f) || (v11 == getTotalPages() - 1 && v13 < 0.f))
		{
			const float winW = Director::getInstance()->getCanvasSize().width;
			v14 = v13 - (v13 * _width) / winW;
		}
		_extendedLayer->setPosition(v10 - v14, 0.f);
	}
	else if (_childMenu)
		_childMenu->onPointerMove(e);
}

// BoomScrollLayer::ccTouchEnded (:28349-28430): a drag of >= 100 px, or a fast one (speed > 0.3) of >= 25 px, moves one page
// unless the drag already crossed into another page; anything else settles back.
void BoomScrollLayer::onPointerUp(PointerEvent* e)
{
	if (!_hasTouch || e->getPointerId() != _touchID)
		return;
	_hasTouch = false;
	const Vec2 loc = GDMenu::pointerToWorld(e);
	int v5 = _page;
	const float v6 = loc.x - _touchX;
	const double now = touchTime();
	const double v8 = now - _touchTime;
	const float v9 = std::fabs(v6);
	float speed;
	if (v8 == 0.0)
		speed = _fastSpeed + 1.f;
	else
		speed = (float)((double)v9 / v8);
	_touchQuotient = speed;
	const float v11 = _minimumTouchLengthToChangePage;
	if (v9 >= v11 || (speed > _minSpeed && v9 >= v11 * 0.25f))
	{
		v5 = pageNumberForPosition(_extendedLayer->getPosition());
		if (v5 == _page)
		{
			if (v6 < 0.f && (_looped || v5 < getTotalPages() - 1))
				++v5;
			else if (v6 > 0.f && (_looped || v5 > 0))
				--v5;
		}
	}
	RefPtr<BoomScrollLayer> guard(this);
	moveToPage(v5);

	// the handlers below see the release after the scroll layer (priority -128 after -138)
	if (_childMenu)
	{
		RefPtr<Menu> m = _childMenu;
		_childMenu = nullptr;
		m->onPointerUp(e);
	}
}

// BoomScrollLayer::ccTouchCancelled (:28491-28513)
void BoomScrollLayer::onPointerCancel(PointerEvent* e)
{
	if (_ignoreTouchCancel || !_hasTouch || e->getPointerId() != _touchID)
		return;
	_hasTouch = false;
	selectPage(_page);
	if (_childMenu)
	{
		RefPtr<Menu> m = _childMenu;
		_childMenu = nullptr;
		m->onPointerCancel(e);
	}
}

void BoomScrollLayer::onExit()
{
	_hasTouch = false;
	_childMenu = nullptr;
	Layer::onExit();
}
