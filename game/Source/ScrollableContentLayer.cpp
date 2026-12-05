#include "ScrollableContentLayer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <new>
#include <unordered_map>

#include "GDMenu.h"
#include "axmol/2d/Layer.h"

using namespace ax;

namespace
{
	// GD's ScrollableContentLayer offset store (static unordered_map<string, float> at 0x165c378, persistScrollOffset 0x6e4a80)
	std::unordered_map<std::string, float>& scrollOffsetStore()
	{
		static std::unordered_map<std::string, float> store;
		return store;
	}

	// GD's touch timestamps are seconds (0x1d0 is a double; deltas feed the fling velocity)
	double nowSeconds()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}
}

// ScrollableContentLayer::create (0x6e5854) + init (0x6e5764)
ScrollableContentLayer* ScrollableContentLayer::create(const Size& size)
{
	auto* ret = new (std::nothrow) ScrollableContentLayer();
	if (ret && ret->initWithSize(size))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

// ScrollableContentLayer::init (0x6e5764): CCLayer::init, setContentSize (the view), anchor (0.5, 0.5), the owned content node
bool ScrollableContentLayer::initWithSize(const Size& size)
{
	if (!ClippingRectangleNode::init()) return false;
	setClippingEnabled(true);
	setIgnoreAnchorPointForPosition(true);   // a CCLayer in GD: placed by its bottom-left corner whatever the anchor
	setContentSize(size);
	setAnchorPoint(Vec2(0.5f, 0.5f));
	_content = Node::create();
	addChild(_content);
	applyContentPosition();
	return true;
}

// ScrollableContentLayer::setViewSize (0x6e5a84): the CCNode::setContentSize override. The clip is GD's worldClipRect
// (x from 0 or 1 to w, y from 2 to h - 2), kept in local space for the scissor
void ScrollableContentLayer::setContentSize(const Size& size)
{
	_viewSize = size;
	ClippingRectangleNode::setContentSize(size);
	const float fx = _horizontal ? 1.f : 0.f;
	setClippingRegion(Rect(fx, 2.f, _viewSize.x - 2.f * fx, _viewSize.y - 4.f));
	clampOffset();
	ensureScrollThumb();
	applyContentPosition();
}

// ScrollableContentLayer::setContentHeight (0x6e5a54)
void ScrollableContentLayer::setContentHeight(float height)
{
	_contentExtent = height;
	clampOffset();
	ensureScrollThumb();
	applyContentPosition();
}

// ScrollableContentLayer::setThumbOpacity (0x6e1c18): the thumb's alpha (default 125)
void ScrollableContentLayer::setThumbOpacity(uint8_t opacity)
{
	_thumbOpacity = opacity;
	if (_thumb) _thumb->setOpacity(opacity);
}

// ScrollableContentLayer::setThumbColor (0x6e1bdc)
void ScrollableContentLayer::setThumbColor(const Color32& color)
{
	_thumbColor = color;
	if (_thumb) _thumb->setColor(color);
}

// ScrollableContentLayer::setThumbOffset (0x6e1f68): the thumb's x offset (the thumb sits 2 px in from the view's right edge)
void ScrollableContentLayer::setThumbOffset(const Vec2& offset)
{
	_thumbOffset = offset;
	updateScrollThumb();
}

// ScrollableContentLayer::setHorizontal (0x6e5be4): the scroll axis flag (decomp body not reviewed beyond the flag)
void ScrollableContentLayer::setHorizontal(bool horizontal)
{
	_horizontal = horizontal;
	clampOffset();
	ensureScrollThumb();
	applyContentPosition();
}

// ScrollableContentLayer::setForwardedTouchesOnly (0x6e1c48): the owned row menus are created disabled
void ScrollableContentLayer::setForwardedTouchesOnly(bool forwarded)
{
	_forwardedTouchesOnly = forwarded;
}

// ScrollableContentLayer::clampOffset (0x6e1c50): the offset stays in [0, content - view]; a clamp kills the fling
void ScrollableContentLayer::clampOffset()
{
	const float view = _horizontal ? _viewSize.x : _viewSize.y;
	float maxScroll = _contentExtent - view;
	if (maxScroll < 0.f) maxScroll = 0.f;
	if (0.f <= _scrollOffset)
	{
		if (maxScroll < _scrollOffset)
		{
			_scrollOffset = maxScroll;
			_flingVelocity = 0.f;
		}
		return;
	}
	_scrollOffset = 0.f;
	_flingVelocity = 0.f;
}

// ScrollableContentLayer::scrollTo (0x6e5ad4)
void ScrollableContentLayer::scrollTo(float offset)
{
	_scrollOffset = offset;
	_bounceVelocity = 0.f;
	clampOffset();
	applyContentPosition();
}

// ScrollableContentLayer::applyContentPosition (0x6e569c): the content node sits at (0, h + offset) (rows hang down from
// its origin), or at (-offset, 0) for a horizontal list; then the thumb, and the mounted rows follow
void ScrollableContentLayer::applyContentPosition()
{
	if (!_content) return;
	if (!_horizontal)
		_content->setPosition(Vec2(0.f, _viewSize.y + _scrollOffset));
	else
		_content->setPosition(Vec2(-_scrollOffset, 0.f));
	updateScrollThumb();
	updateVirtualRows();
}

// ScrollableContentLayer::ensureScrollThumb (0x6e1cb8): a 3 px white bar, top-right anchored, while the content overflows
void ScrollableContentLayer::ensureScrollThumb()
{
	if (!_horizontal)
	{
		if (_viewSize.y < _contentExtent)
		{
			if (!_thumb)
			{
				_thumb = LayerColor::create(Color32(_thumbColor.r, _thumbColor.g, _thumbColor.b, _thumbOpacity));
				_thumb->setIgnoreAnchorPointForPosition(false);   // (axmol's LayerColor ignores it by default: the bar left the clip)
				_thumb->setAnchorPoint(Vec2(1.f, 1.f));
				_thumb->setVisible(false);
				addChild(_thumb, 100);
			}
		}
		else if (_thumb)
		{
			_thumb->removeFromParentAndCleanup(true);
			_thumb = nullptr;
		}
	}
}

// ScrollableContentLayer::updateScrollThumb (0x6e1dcc): the track is h - 6, the thumb is h / content of it (min 8, max the
// track), and it slides over the track by offset / maxScroll
void ScrollableContentLayer::updateScrollThumb()
{
	if (!_thumb) return;
	const float view = _horizontal ? _viewSize.x : _viewSize.y;
	const float maxScroll = _contentExtent - view;
	if (maxScroll <= 0.f)
	{
		_thumb->setVisible(false);
		return;
	}
	_thumb->setVisible(true);
	const float h = _viewSize.y;
	const float track = h - 6.f;
	float thumbH = (h / _contentExtent) * track;
	if (thumbH < 8.f) thumbH = 8.f;
	if (track < thumbH) thumbH = track;
	float t = _scrollOffset / maxScroll;
	if (t < 0.f) t = 0.f;
	if (1.f < t) t = 1.f;
	const float y = (h - 3.f) - t * (track - thumbH);
	_thumb->setContentSize(Size(3.f, thumbH));
	_thumb->setPosition(Vec2((_viewSize.x - 2.f) + _thumbOffset.x, y));
}

// ScrollableContentLayer::updateVirtualRows (0x6e540c): the rows that overlap [offset - margin, offset + view + margin] are
// mounted, the others unmounted. The mounted range is kept so a scroll only touches the rows at its two edges
void ScrollableContentLayer::updateVirtualRows()
{
	if (!_source) return;
	if (_updatingRows) return;
	const int n = (int)_rowOffsets.size() - 1;
	if (n < 1) return;

	const float view = _horizontal ? _viewSize.x : _viewSize.y;
	const float lo = _scrollOffset - _margin;
	const float hi = _scrollOffset + _margin + view;

	// first = the row containing lo: the count of offsets[1..n] that are <= lo (clamped to the last row)
	int first = (int)(std::upper_bound(_rowOffsets.begin() + 1, _rowOffsets.begin() + n + 1, lo) - (_rowOffsets.begin() + 1));
	if (n <= first) first = n - 1;
	// last = the row before the first offset that reaches hi, never before first
	const int below = (int)(std::lower_bound(_rowOffsets.begin(), _rowOffsets.begin() + n, hi) - _rowOffsets.begin());
	int last = below - 1;
	if (first > last) last = first;

	if (_firstRow == first && _lastRow == last) return;

	_updatingRows = true;
	if (_firstRow >= 0)
	{
		if (last < _firstRow || _lastRow < first)
		{
			unmountAllRows();
		}
		else
		{
			for (int i = _firstRow; i < first; ++i) unmountRowSlot(i);
			for (int i = _lastRow; last < i; --i) unmountRowSlot(i);
		}
	}
	for (int i = first; i <= last; ++i)
	{
		if (_rowSlots.find(i) == _rowSlots.end()) mountRowSlot(i);
	}
	_firstRow = first;
	_lastRow = last;
	_updatingRows = false;
}

// ScrollableContentLayer::mountRowSlot (0x6e4fb0): a row node (view width, the row's height) hangs from the content node at
// y = -offsets[row + 1]; its owned menu is added at z 10; the owner then builds the row into the node
void ScrollableContentLayer::mountRowSlot(int row)
{
	const float top = _rowOffsets[row];
	const float bottom = _rowOffsets[row + 1];
	auto* node = Node::create();
	node->setContentSize(Size(_viewSize.x, bottom - top));
	node->setPosition(Vec2(0.f, -bottom));
	GDMenu* menu = createOwnedMenu();
	node->addChild(menu, 10);
	_content->addChild(node);
	RowSlot slot;
	slot.row = node;
	slot.menu = menu;
	_rowSlots[row] = slot;
	_source->mountVirtualRow(row, node, menu);
}

// ScrollableContentLayer::unmountRowSlot (0x6e519c): the owner unmounts the row, then the node is removed
void ScrollableContentLayer::unmountRowSlot(int row)
{
	auto it = _rowSlots.find(row);
	if (it == _rowSlots.end()) return;
	RowSlot slot = it->second;
	if (_source) _source->unmountVirtualRow(row, slot.row);
	slot.row->removeFromParentAndCleanup(true);
	_rowSlots.erase(row);
}

// ScrollableContentLayer::unmountAllRows (0x6e52dc): every mounted row goes, with the re-entrancy guard held
void ScrollableContentLayer::unmountAllRows()
{
	const bool saved = _updatingRows;
	_updatingRows = true;
	while (!_rowSlots.empty()) unmountRowSlot(_rowSlots.begin()->first);
	_updatingRows = saved;
	_firstRow = -1;
	_lastRow = -1;
}

// ScrollableContentLayer::createOwnedMenu (0x6e24bc): one menu per row, at the origin
GDMenu* ScrollableContentLayer::createOwnedMenu()
{
	auto* menu = GDMenu::create();
	menu->setPosition(Vec2::zero);
	if (_forwardedTouchesOnly) menu->setEnabled(false);
	return menu;
}

// ScrollableContentLayer::setVirtualRows (0x6e6390): the row source and its layout. offsets[i] is the top of row i (the
// first row starts at `top`), offsets[count] is the end of the rows, and the content is at least the view tall
void ScrollableContentLayer::setVirtualRows(VirtualRowSource* source, float margin, float top, float bottom)
{
	ensureOwnedContentNode();
	unmountAllRows();
	_source = source;
	if (margin < 0.f) margin = 0.f;
	_margin = margin;
	_rowTop = top;
	_rowBottom = bottom;

	int count = source ? source->virtualRowCount() : 0;
	if (count < 0) count = 0;
	_rowOffsets.assign(count + 1, 0.f);
	float y = top;
	for (int i = 0; i < count; ++i)
	{
		_rowOffsets[i] = y;
		y += source->virtualRowHeight(i);
	}
	_rowOffsets[count] = y;
	y += bottom;

	const float view = _horizontal ? _viewSize.x : _viewSize.y;
	if (y < view) y = view;
	_contentExtent = y;

	clampOffset();
	ensureScrollThumb();
	applyContentPosition();
}

// ScrollableContentLayer::ensureOwnedContentNode (0x6e60e4): the node the owner builds its content into
Node* ScrollableContentLayer::ensureOwnedContentNode()
{
	if (!_content)
	{
		_content = Node::create();
		addChild(_content);
		applyContentPosition();
	}
	return _content;
}

// ScrollableContentLayer::mountedVirtualRow (0x6e2a00)
Node* ScrollableContentLayer::mountedVirtualRow(int row)
{
	auto it = _rowSlots.find(row);
	return it == _rowSlots.end() ? nullptr : it->second.row;
}

// ScrollableContentLayer::persistScrollOffset (0x6e4a80)
void ScrollableContentLayer::persistScrollOffset(const std::string& key)
{
	scrollOffsetStore()[key] = _scrollOffset;
}

// ScrollableContentLayer::restoreScrollOffset (0x6e5b04)
bool ScrollableContentLayer::restoreScrollOffset(const std::string& key)
{
	auto it = scrollOffsetStore().find(key);
	if (it == scrollOffsetStore().end()) return false;
	scrollTo(it->second);
	return true;
}

// ScrollableContentLayer::touchInsideClip (0x6e2438): the point must be inside this list's clip and every enclosing
// scrollable list's clip
bool ScrollableContentLayer::touchInsideClip(const Vec2& p)
{
	for (Node* n = this; n; n = n->getParent())
	{
		auto* s = dynamic_cast<ScrollableContentLayer*>(n);
		if (s && !s->worldClipRect().containsPoint(p)) return false;
	}
	return true;
}

// ScrollableContentLayer::worldClipRect (0x6e22f4): the clip rect in world space
Rect ScrollableContentLayer::worldClipRect()
{
	const float fx = _horizontal ? 1.f : 0.f;
	const Vec2 a = convertToWorldSpace(Vec2(fx, 2.f));
	const Vec2 b = convertToWorldSpace(Vec2(_viewSize.x - fx, _viewSize.y - 2.f));
	return Rect(a.x, a.y, b.x - a.x, b.y - a.y);
}

// ScrollableContentLayer::handleTouchBegan (0x6e1f90): a press inside the list (when the content overflows) starts a
// drag; a press on the thumb starts a thumb drag
bool ScrollableContentLayer::handleTouchBegan(const Vec2& p)
{
	if (_touching) return false;
	const float extent = _horizontal ? _viewSize.x : _viewSize.y;
	if (_contentExtent <= extent) return false;

	_touching = true;
	_touchStart = p;
	_touchPrev = p;
	_touchTime = nowSeconds();
	_dragging = false;
	_pendingCancel = false;
	_thumbDrag = false;
	_flingVelocity = 0.f;
	_bounceVelocity = 0.f;

	if (_thumb && _thumb->isVisible())
	{
		const Vec2 local = convertToNodeSpace(_touchStart);
		const float thumbH = _thumb->getContentSize().y;
		const float thumbY = _thumb->getPosition().y;
		const float thumbX = (_viewSize.x - 2.f) + _thumbOffset.x;
		const Rect hit((thumbX - 3.f) - 8.f, (thumbY - thumbH) - 2.f, 19.f, thumbH + 4.f);
		if (hit.containsPoint(local))
		{
			_thumbDrag = true;
			_dragging = true;
			_pendingCancel = true;
			_thumbStartY = _touchStart.y;
			_thumbStartOffset = _scrollOffset;
		}
	}
	unscheduleUpdate();
	return true;
}

// ScrollableContentLayer::handleTouchMoved (0x6e5bf0): scrolling starts past 8 px; half resistance past an end (up to
// 30 px); fling velocity = last step per second. A thumb drag maps the finger onto the track
void ScrollableContentLayer::handleTouchMoved(const Vec2& p)
{
	if (!_touching) return;
	const float x = p.x;
	const float y = p.y;
	const double now = nowSeconds();
	const double prevTime = _touchTime;
	const float h = _viewSize.y;
	const float extent = _horizontal ? _viewSize.x : _viewSize.y;

	float maxScroll = _contentExtent - extent;
	if (maxScroll < 0.f) maxScroll = 0.f;
	const float delta = _horizontal ? (_touchPrev.x - x) : (y - _touchPrev.y);

	if (!_thumbDrag)
	{
		// GD keeps the dragged distance in the same local it uses for the x of the previous point (see the note below)
		float xOrDist = x;
		if (!_dragging)
		{
			const float dist = _horizontal ? (x - _touchStart.x) : (y - _touchStart.y);
			xOrDist = dist;
			if (std::fabs(dist) < 8.f) return;
			_dragging = true;
			_pendingCancel = true;
		}
		const float off = _scrollOffset;
		const float k = (((delta < 0.f) && (off < 0.f)) || ((maxScroll < off) && (0.f < delta))) ? 0.5f : 1.f;
		const float v = off + delta * k;
		if (-30.f <= v)
		{
			if (maxScroll + 30.f < v)
				_scrollOffset = maxScroll + 30.f;
			else
				_scrollOffset = v;
		}
		else
		{
			_scrollOffset = -30.f;
		}
		applyContentPosition();
		const double dt = now - prevTime;
		if (-1.8890965651771773e+26 < dt) _flingVelocity = delta / (float)dt;
		_touchPrev = Vec2(xOrDist, y);
		_touchTime = now;
	}
	else
	{
		const float track = h - 6.f;
		float thumbH = (h / _contentExtent) * track;
		if (thumbH < 8.f) thumbH = 8.f;
		if (track < thumbH) thumbH = track;
		float range = track - thumbH;
		if (range < 1.f) range = 1.f;
		_scrollOffset = _thumbStartOffset - (maxScroll / range) * (y - _thumbStartY);
		clampOffset();
		applyContentPosition();
		_flingVelocity = 0.f;
		_touchPrev = Vec2(x, y);
		_touchTime = now;
	}
}

// ScrollableContentLayer::handleTouchEnded (0x6e2188): out of range it bounces back (update), in range a fast drag flings
// (update). The release resets the touch
void ScrollableContentLayer::handleTouchEnded(const Vec2& /*p*/)
{
	if (!_touching) return;
	const float extent = _horizontal ? _viewSize.x : _viewSize.y;
	float maxScroll = _contentExtent - extent;
	if (maxScroll < 0.f) maxScroll = 0.f;

	if (_scrollOffset < 0.f || maxScroll < _scrollOffset)
	{
		if (!_thumbDrag)
		{
			_flingVelocity = 0.f;
			scheduleUpdate();
		}
		else
		{
			_flingVelocity = 0.f;
		}
	}
	else if (!_thumbDrag && _dragging && 2.f < std::fabs(_flingVelocity))
	{
		// NOTE: GD also gates the fling on a time test whose constants do not decode from the dump (not ported)
		scheduleUpdate();
	}
	else
	{
		_flingVelocity = 0.f;
	}
	_dragging = false;
	_thumbDrag = false;
	_touching = false;
}

// ScrollableContentLayer::handleTouchCancelled (0x6e22a8)
void ScrollableContentLayer::handleTouchCancelled()
{
	if (!_touching) return;
	_dragging = false;
	_touching = false;
	_pendingCancel = false;
	_thumbDrag = false;
	_flingVelocity = 0.f;
	_bounceVelocity = 0.f;
	unscheduleUpdate();
}

// ScrollableContentLayer::feedTouchBegan (0x6e2818): taken only inside the clip. The item-level forwarding of GD
// (itemTouchBegan) is not ported: OpenDash's GDMenu rows receive pointer events from the engine
void ScrollableContentLayer::feedTouchBegan(const Vec2& p)
{
	if (touchInsideClip(p)) handleTouchBegan(p);
}

// ScrollableContentLayer::feedTouchMoved (0x6e5e70)
void ScrollableContentLayer::feedTouchMoved(const Vec2& p)
{
	handleTouchMoved(p);
}

// ScrollableContentLayer::feedTouchEnded (0x6e294c)
void ScrollableContentLayer::feedTouchEnded(const Vec2& p)
{
	handleTouchEnded(p);
}

// ScrollableContentLayer::feedTouchCancelled (0x6e29b8)
void ScrollableContentLayer::feedTouchCancelled(const Vec2& /*p*/)
{
	handleTouchCancelled();
}

// ScrollableContentLayer::update (0x6e5eec): the scheduled step. Out of range the offset eases back to the end
// (exp(-12 dt)); a bounce velocity decays by 15 dt per second; the fling decays by 0.95^(60 dt) per 60 Hz step
void ScrollableContentLayer::update(float dt)
{
	const float extent = _horizontal ? _viewSize.x : _viewSize.y;
	float maxScroll = _contentExtent - extent;
	if (maxScroll < 0.f) maxScroll = 0.f;

	bool fling = false;
	if (_bounceVelocity == 0.f)
	{
		const float a = _scrollOffset;
		if (a < 0.f || maxScroll < a)
		{
			const float target = (a < 0.f) ? 0.f : maxScroll;
			const float e = std::exp(dt * -12.f);
			_flingVelocity = 0.f;
			_scrollOffset = a + (1.f - e) * (target - a);
			if (std::fabs(_scrollOffset - target) < 0.5f) _scrollOffset = target;
		}
		else
		{
			fling = true;
		}
	}
	else
	{
		float step = _bounceVelocity * dt * 15.f;
		float rest = _bounceVelocity - step;
		if (std::fabs(rest) < 0.1f)
		{
			step += rest;
			rest = 0.f;
		}
		_bounceVelocity = rest;
		const float cand = step + _scrollOffset;
		if (cand < 0.f)
		{
			_scrollOffset = 0.f;
			_bounceVelocity = 0.f;
		}
		else if (cand <= maxScroll)
		{
			_scrollOffset = cand;
		}
		else
		{
			_scrollOffset = maxScroll;
			_bounceVelocity = 0.f;
		}
		fling = true;
	}

	if (fling && _flingVelocity != 0.f)
	{
		_scrollOffset = _scrollOffset + _flingVelocity * dt;
		_flingVelocity = std::pow(0.95f, dt * 60.f) * _flingVelocity;
		if (std::fabs(_flingVelocity) < 2.f) _flingVelocity = 0.f;
	}
	applyContentPosition();

	if (0.f <= _scrollOffset && _bounceVelocity == 0.f && _scrollOffset <= maxScroll && _flingVelocity == 0.f)
		unscheduleUpdate();
}
