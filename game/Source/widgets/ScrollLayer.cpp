#include "widgets/ScrollLayer.h"

#include "DropDownLayer.h"
#include "GDMenu.h"
#include "PopupLayer.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"

USING_NS_AX;

namespace widgets
{

GenericContentLayer* GenericContentLayer::create(float width, float height)
{
	auto ret = new GenericContentLayer();
	if (ret->initWithColor(Color32(0, 0, 0, 0), width, height))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

void GenericContentLayer::setPosition(const Vec2& pos)
{
	setPosition(pos.x, pos.y);
}

// GenericContentLayer::Impl::setPosition
void GenericContentLayer::setPosition(float x, float y)
{
	auto parent = getParent();
	const float scaledH = getContentSize().height * getScaleY();
	if (parent && parent->getContentSize().height > scaledH)
		LayerColor::setPosition(x, parent->getContentSize().height - scaledH);
	else
		LayerColor::setPosition(x, y);

	const float viewH = parent ? parent->getContentSize().height : 0.f;
	for (auto child : getChildren())
	{
		const float childY = getPositionY() + child->getPositionY();
		const Vec2 anchor = child->isIgnoreAnchorPointForPosition() ? Vec2::zero : child->getAnchorPoint();
		const float scaleY = child->getScaleY();
		const float h = child->getContentSize().height * child->getScaleY();
		const float childTop = scaleY * (childY + (1.f - anchor.y) * h);
		const float childBottom = scaleY * (childY - child->getAnchorPoint().y * h);
		child->setVisible(childTop > 0 && childBottom < viewH);
	}
}

ScrollLayer* ScrollLayer::create(const Vec2& size, bool scrollWheelEnabled, bool vertical)
{
	auto ret = new ScrollLayer();
	if (ret->init(size, scrollWheelEnabled, vertical))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

bool ScrollLayer::init(const Vec2& size, bool scrollWheelEnabled, bool vertical)
{
	if (!ClippingRectangleNode::init())
		return false;
	setContentSize(size);
	setPosition(0.f, 0.f);
	setClippingEnabled(true);
	m_scrollWheelEnabled = scrollWheelEnabled;
	m_disableVertical = !vertical;
	m_disableHorizontal = vertical;

	m_contentLayer = GenericContentLayer::create(size.x, size.y);
	m_contentLayer->setName("content-layer");
	m_contentLayer->setAnchorPoint({0.f, 0.f});
	addChild(m_contentLayer);
	setName("ScrollLayer");

	auto listener = PointerEventListener::create();
	listener->onPointerHitTest = [this](PointerEvent* e, const Camera*, Vec3*) {
		for (Node* n = this; n; n = n->getParent())
			if (!n->isVisible())
				return false;
		if (e->getPhase() == InputPhase::PointerScroll)
			return true;
		const Vec2 p = convertToNodeSpace(GDMenu::pointerToWorld(e));
		return Rect(0.f, 0.f, getContentSize().width, getContentSize().height).containsPoint(p);
	};
	listener->onPointerDown = [this](PointerEvent* e) { return touchBegan(e); };
	listener->onPointerMove = [this](PointerEvent* e) { touchMoved(e); };
	listener->onPointerUp = [this](PointerEvent* e) { touchEnded(e); };
	listener->onPointerCancel = [this](PointerEvent* e) { touchCancelled(e); };
	listener->onPointerScroll = [this](PointerEvent* e) {
		if (!m_scrollWheelEnabled || !isTopmost() || e->getScrollY() == 0.f)
			return false;
		// libcocos2d CCEGLView::onGLFWMouseScrollCallback: -12 per notch up, +12 down (axmol's scroll y is the negated
		// GLFW y offset - up is negative)
		scrollLayer(e->getScrollY() < 0.f ? -12.f : 12.f);
		return true;
	};
	_eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
	return true;
}

void ScrollLayer::setContentSize(const Vec2& size)
{
	ClippingRectangleNode::setContentSize(size);
	setClippingRegion(Rect(0.f, 0.f, size.x, size.y));
}

float ScrollLayer::getMinY() const
{
	return getContentSize().height - m_contentLayer->getContentSize().height - m_peekLimitTop;
}

// a list under another popup (an alert shown over it) does not take the wheel
bool ScrollLayer::isTopmost() const
{
	const Node* owner = this;
	for (const Node* n = this; n && n->getParent(); n = n->getParent())
	{
		owner = n;
		if (dynamic_cast<const PopupLayer*>(n) || dynamic_cast<const DropDownLayer*>(n))
			break;
	}
	const Node* host = owner->getParent();
	if (!host)
		return true;
	bool after = false;
	for (auto c : host->getChildren())
	{
		if (c == owner)
		{
			after = true;
			continue;
		}
		if (after && c->isVisible() && (dynamic_cast<PopupLayer*>(c) || dynamic_cast<DropDownLayer*>(c)))
			return false;
	}
	return true;
}

void ScrollLayer::scrollingEnd()
{
	m_contentLayer->stopAllActions();
	m_notAtEndOfScroll = false;
}

// CCScrollLayerExt::ccTouchBegan
bool ScrollLayer::touchBegan(PointerEvent* e)
{
	if (m_disableMovement)
		return false;
	for (Node* n = this; n; n = n->getParent())
		if (!n->isVisible())
			return false;
	const Vec2 world = GDMenu::pointerToWorld(e);
	m_touchId = (int)e->getPointerId();
	m_touchLastPos = world;
	m_touchStartPos = world;
	const Vec2 p = convertToNodeSpace(world);
	if (!Rect(0.f, 0.f, getContentSize().width, getContentSize().height).containsPoint(p))
	{
		m_touchId = -1;
		return false;
	}
	m_contentLayer->stopAllActions();
	m_touchTime = std::chrono::steady_clock::now();
	m_touchDown = true;
	return true;
}

// CCScrollLayerExt::ccTouchMoved
void ScrollLayer::touchMoved(PointerEvent* e)
{
	if (!m_touchDown || (int)e->getPointerId() != m_touchId)
		return;
	const Vec2 world = GDMenu::pointerToWorld(e);
	Vec2 delta = world - m_touchLastPos;
	if (m_disableVertical)
		delta.y = 0.f;
	else if (m_disableHorizontal)
		delta.x = 0.f;
	Vec2 pos = m_contentLayer->getPosition() + delta;
	const float lo = getMinY() - m_scrollLimitTop;
	if (pos.y < lo)
		pos.y = lo;
	else if (pos.y > getMaxY() + m_scrollLimitBottom)
		pos.y = getMaxY() + m_scrollLimitBottom;
	m_contentLayer->setPosition(pos);
	m_notAtEndOfScroll = true;
	m_touchLastPos = world;
}

// CCScrollLayerExt::ccTouchEnded
void ScrollLayer::touchEnded(PointerEvent* e)
{
	if (!m_touchDown || (int)e->getPointerId() != m_touchId)
		return;
	const Vec2 world = GDMenu::pointerToWorld(e);
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_touchTime).count();
	const float speed = (float)(world.distance(m_touchStartPos) / ms);
	m_touchDown = false;
	m_touchId = -1;
	if (speed < 0.5f)
	{
		constraintContent();
		return;
	}
	m_contentLayer->stopAllActions();
	Vec2 delta = world - m_touchStartPos;
	if (m_disableVertical)
		delta.y = 0.f;
	else if (m_disableHorizontal)
		delta.x = 0.f;
	const float minY = getMinY();
	const float top = getMaxY() + m_scrollLimitBottom;
	const Vec2 pos = m_contentLayer->getPosition();
	float duration;
	if (pos.y + delta.y <= top)
	{
		if (pos.y + delta.y >= minY - m_scrollLimitTop)
			duration = 0.3f;
		else
		{
			delta.y = (minY - m_scrollLimitTop) - pos.y;
			duration = 0.1f;
		}
	}
	else
	{
		delta.y = top - pos.y;
		duration = 0.1f;
	}
	constraintContent();
	m_contentLayer->runAction(Sequence::create(EaseOut::create(MoveBy::create(duration, delta), 2.f),
											   CallFunc::create([this] { constraintContent(); }), nullptr));
	m_notAtEndOfScroll = true;
}

void ScrollLayer::touchCancelled(PointerEvent*)
{
	m_touchDown = false;
	m_touchId = -1;
	constraintContent();
}

void ScrollLayer::constraintContent()
{
	doConstraintContent(false);
}

// CCScrollLayerExt::doConstraintContent
void ScrollLayer::doConstraintContent(bool instant)
{
	const Vec2 pos = m_contentLayer->getPosition();
	const float minY = getMinY();
	float target = getMaxY();
	if (pos.y <= target)
	{
		if (pos.y >= minY)
			return;
		target = minY;
	}
	m_contentLayer->stopAllActions();
	if (instant)
	{
		m_contentLayer->setPosition(pos.x, target);
		scrollingEnd();
		return;
	}
	m_contentLayer->runAction(Sequence::create(EaseInOut::create(MoveTo::create(0.3f, Vec2(pos.x, target)), 2.f),
											   CallFunc::create([this] { scrollingEnd(); }), nullptr));
}

// CCScrollLayerExt::scrollLayer
void ScrollLayer::scrollLayer(float y)
{
	Vec2 pos = m_contentLayer->getPosition() + Vec2(0.f, y);
	const float minY = getMinY();
	if (pos.y < minY)
		pos.y = minY;
	else if (pos.y > getMaxY())
		pos.y = getMaxY();
	m_contentLayer->setPosition(pos);
}

void ScrollLayer::moveToTop()
{
	m_contentLayer->setPosition(m_contentLayer->getPositionX(), getMinY());
}

// ScrollLayer::scrollToTop
void ScrollLayer::scrollToTop()
{
	m_contentLayer->setPositionY(-m_contentLayer->getContentSize().height + getContentSize().height);
}

}  // namespace widgets
