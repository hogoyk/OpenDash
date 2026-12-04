#pragma once

// GD 2.2091 ScrollableContentLayer (Android scl.ann.c 0x6e1984-0x6e6390): fling / bounce / thumb arithmetic verbatim. Not ported:
// sections, wheel, item-level touch forwarding (GDMenu rows get pointer events from the engine).

#include <map>
#include <string>
#include <vector>

#include "axmol/2d/ClippingRectangleNode.h"

namespace ax
{
	class LayerColor;
	class Menu;
}

class GDMenu;

// The rows of a ScrollableContentLayer (GD's virtual row source: the owner's virtualRowCount / virtualRowHeight /
// mountVirtualRow / unmountVirtualRow). GD sets the vtable slots 0x00 / 0x08 / 0x10 / 0x18 in this order.
class VirtualRowSource
{
  public:
	virtual ~VirtualRowSource() = default;
	virtual int virtualRowCount() = 0;
	virtual float virtualRowHeight(int row) = 0;
	virtual void mountVirtualRow(int row, ax::Node* parent, ax::Menu* menu) = 0;
	virtual void unmountVirtualRow(int row, ax::Node* parent) {}   // VirtualRowSource::unmountVirtualRow (0xa4f5bc): empty
};

class ScrollableContentLayer : public ax::ClippingRectangleNode
{
	// DeathHistogram drives its layout / drag state directly, as GD does through the raw offsets
	friend class DeathHistogram;

  public:
	static ScrollableContentLayer* create(const ax::Size& size);   // 0x6e5854 (create) + 0x6e5764 (init)

	// CCNode::setContentSize override (GD vtable 0x140 -> ScrollableContentLayer::setViewSize 0x6e5a84)
	void setContentSize(const ax::Size& size) override;
	void update(float dt) override;   // ScrollableContentLayer::update (0x6e5eec): the scheduled fling / bounce

	void setThumbOpacity(uint8_t opacity);     // 0x6e1c18
	void setThumbColor(const ax::Color32& color);   // 0x6e1bdc
	void setThumbOffset(const ax::Vec2& offset);    // 0x6e1f68
	void setHorizontal(bool horizontal);            // 0x6e5be4
	void setForwardedTouchesOnly(bool forwarded);   // 0x6e1c48

	// Touch input. OpenDash passes world points (GD passed CCTouch*). feedTouchBegan only takes the touch when it is
	// inside the clip (touchInsideClip, GD's virtual 0x480 gate).
	void feedTouchBegan(const ax::Vec2& p);      // 0x6e2818
	void feedTouchMoved(const ax::Vec2& p);      // 0x6e5e70
	void feedTouchEnded(const ax::Vec2& p);      // 0x6e294c
	void feedTouchCancelled(const ax::Vec2& p);  // 0x6e29b8

	void setVirtualRows(VirtualRowSource* source, float margin, float top, float bottom);   // 0x6e6390
	ax::Node* ensureOwnedContentNode();          // 0x6e60e4
	void setContentHeight(float height);         // 0x6e5a54
	ax::Node* mountedVirtualRow(int row);        // 0x6e2a00 (row node if mounted, else null)

	void persistScrollOffset(const std::string& key);   // 0x6e4a80
	bool restoreScrollOffset(const std::string& key);   // 0x6e5b04

  private:
	bool initWithSize(const ax::Size& size);   // 0x6e5764

	void clampOffset();                // 0x6e1c50
	void scrollTo(float offset);       // 0x6e5ad4
	void applyContentPosition();       // 0x6e569c
	void ensureScrollThumb();          // 0x6e1cb8
	void updateScrollThumb();          // 0x6e1dcc
	void updateVirtualRows();          // 0x6e540c
	void mountRowSlot(int row);        // 0x6e4fb0
	void unmountRowSlot(int row);      // 0x6e519c
	void unmountAllRows();             // 0x6e52dc
	GDMenu* createOwnedMenu();         // 0x6e24bc
	bool touchInsideClip(const ax::Vec2& p);   // 0x6e2438
	ax::Rect worldClipRect();          // 0x6e22f4

	bool handleTouchBegan(const ax::Vec2& p);   // 0x6e1f90
	void handleTouchMoved(const ax::Vec2& p);   // 0x6e5bf0
	void handleTouchEnded(const ax::Vec2& p);   // 0x6e2188
	void handleTouchCancelled();                // 0x6e22a8

	struct RowSlot
	{
		ax::Node* row = nullptr;   // GD map value [5]
		GDMenu* menu = nullptr;    // GD map value [6]
	};

	// Layout (GD offsets in the comments; the view size is GD's CCSize at +0x1a8, the content extent at +0x1b0)
	ax::Node* _content = nullptr;            // +0x1a0 owned content node
	ax::Size _viewSize;                      // +0x1a8 / +0x1ac
	float _contentExtent = 0.f;              // +0x1b0
	float _scrollOffset = 0.f;               // +0x1b4
	bool _touching = false;                  // +0x1b8 (GD: the touch id, -1 when none)
	ax::Vec2 _touchStart;                    // +0x1bc
	ax::Vec2 _touchPrev;                     // +0x1c4
	double _touchTime = 0.0;                 // +0x1d0 (seconds)
	float _flingVelocity = 0.f;              // +0x1d8
	float _bounceVelocity = 0.f;             // +0x1dc
	bool _dragging = false;                  // +0x1e0
	bool _pendingCancel = false;             // +0x1e1
	ax::LayerColor* _thumb = nullptr;        // +0x1e8
	ax::Color32 _thumbColor = ax::Color32(255, 255, 255);   // +0x1f0
	uint8_t _thumbOpacity = 125;             // +0x1f3
	ax::Vec2 _thumbOffset;                   // +0x1f4
	bool _thumbDrag = false;                 // +0x1fc
	float _thumbStartY = 0.f;                // +0x200
	float _thumbStartOffset = 0.f;           // +0x204
	bool _forwardedTouchesOnly = false;      // +0x20c
	bool _horizontal = false;                // +0x248

	// Virtual rows
	VirtualRowSource* _source = nullptr;     // +0x250
	float _margin = 0.f;                     // +0x258 (the 64 px prefetch band; setVirtualRows' first float)
	float _rowTop = 0.f;                     // +0x25c
	float _rowBottom = 0.f;                  // +0x260
	std::vector<float> _rowOffsets;          // +0x268..+0x270: row i starts at _rowOffsets[i]; [count] = end
	std::map<int, RowSlot> _rowSlots;        // +0x280..+0x290
	int _firstRow = -1;                      // +0x298 (mounted range, -1 when none)
	int _lastRow = -1;                       // +0x29c
	bool _updatingRows = false;              // +0x2a0 (re-entrancy guard of the mount loop)
};
