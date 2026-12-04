#include "DeathHistogram.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <new>

#include "GameManager.h"
#include "GameToolbox/getTextureString.h"
#include "axmol/2d/DrawNode.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Types.h"

using namespace ax;

namespace
{
	// the chat-font gold of the axis labels (0x78c8ff: r 255, g 200, b 120)
	const Color32 kAxisGold(255, 200, 120);
	// the attempt-line / progression label grey (0x969696)
	const Color32 kGrey(150, 150, 150);
	// the bars of attempts that reached the top (GD's green: 0x2deb19 as bytes 19 eb 2d -> r 25, g 235, b 45)
	const Color32 kTopGreen(25, 235, 45);

	// A placed value label (GD DtLabelPlacer::Entry, 24 bytes: label, x0, x1, y0, y1). A label whose box overlaps an
	// earlier one in y is hidden (setVisible false) and not kept
	struct DhLabelEntry
	{
		Label* label;
		float x0, x1, y0, y1;
	};

	Label* bigLabel(const std::string& text, float scale)
	{
		auto* lbl = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
		lbl->setScale(scale);
		return lbl;
	}

	Label* chatLabel(const std::string& text)
	{
		return Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), text);
	}

	// the bar value text: "%i" below 1000, "%i.%ik" from 1000 (rounded to 0.1k), "10k" at 99.5k, "%ik" from 10000
	// (setSurvival / setData)
	std::string abbreviated(int v)
	{
		if (v < 10000)
		{
			if (v < 1000) return std::to_string(v);
			const int t = (v + 0x32) / 100;
			if (t == 100) return "10k";
			return std::to_string(t / 10) + "." + std::to_string(t % 10) + "k";
		}
		return std::to_string((v + 500) / 1000) + "k";
	}

	// the bar label's font scale: 0.26 for text longer than 2 characters, else the base scale
	float barLabelScale(const std::string& text, float base)
	{
		return text.size() > 2 ? 0.26f : base;
	}

	// DeathHistogram's collision placer (GD DtLabelPlacer). The label's box is kept when it does not overlap a kept label
	// in y: the entries are sorted by x, and the scan walks back while the new box still reaches the previous entry's right edge
	void placeLabel(std::vector<DhLabelEntry>& placed, Label* lbl, float x0, float x1, float y0, float y1)
	{
		if (!placed.empty() && x0 < placed.back().x1)
		{
			for (size_t j = placed.size() - 1;; --j)
			{
				if (placed[j].y0 < y1 && y0 < placed[j].y1)
				{
					lbl->setVisible(false);
					return;
				}
				if (j == 0) break;
				if (!(x0 < placed[j - 1].x1)) break;
			}
		}
		placed.push_back(DhLabelEntry{lbl, x0, x1, y0, y1});
	}

	// the value label of a bar (GD: setScale, addChild z 1, the box (x +- half width + 1, y +- half height), placeLabel)
	void addBarLabel(Node* content, Label* lbl, float x, float y, float scale, std::vector<DhLabelEntry>& placed)
	{
		lbl->setScale(scale);
		lbl->setPosition(Vec2(x, y));
		content->addChild(lbl, 1);
		const float halfW = lbl->getContentSize().x * scale * 0.5f + 1.f;
		const float halfH = lbl->getContentSize().y * scale * 0.5f;
		placeLabel(placed, lbl, x - halfW, x + halfW, y - halfH, y + halfH);
	}

	// FUN_00d97d5c (0xc97d5c): the bar colour for t (0 red end, 1 green end): two linear ramps split at 0.5, (255, 25, 15)
	// above 1
	Color32 rampColor(float t)
	{
		if (t < 0.5f)
		{
			const float f = (t < 0.f ? 0.f : t) * 2.f;
			const int r = (int)(230.f * f + 25.f);
			const int g = (int)(235.f + f * -30.f);
			const int b = (int)(45.f + -45.f * f);
			return Color32((uint8_t)r, (uint8_t)g, (uint8_t)b);
		}
		if (t <= 1.f)
		{
			const float f = (t - 0.5f) + (t - 0.5f);
			const int r = (int)(255.f + f * 0.f);
			const int g = (int)(205.f + -180.f * f);
			const int b = (int)(f * 15.f + 0.f);
			return Color32((uint8_t)r, (uint8_t)g, (uint8_t)b);
		}
		return Color32(255, 25, 15);
	}

	// FUN_00d981e8 (0xc981e8): one bar at x (centred), width w, height h, on parent: a black 2 px border (w+4, h+4) at y 33,
	// the colour bar (w, h) at y 35, and a gradient cap (gradientBar, rotated -90, additive) at the bar's top, lightened
	void drawBar(float x, float w, float h, Node* parent, const Color32& c)
	{
		auto* border = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
		border->setAnchorPoint(Vec2(0.5f, 0.f));
		const Size bs = border->getContentSize();
		border->setScaleX((w + 4.f) / bs.x);
		border->setScaleY((h + 4.f) / bs.y);
		border->setColor(Color32(0, 0, 0));
		border->setPosition(Vec2(x, 33.f));
		parent->addChild(border);

		auto* bar = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
		bar->setAnchorPoint(Vec2(0.5f, 0.f));
		const Size cs = bar->getContentSize();
		bar->setScaleX(w / cs.x);
		bar->setScaleY(h / cs.y);
		bar->setColor(c);
		bar->setPosition(Vec2(x, 35.f));
		parent->addChild(bar);

		auto* glow = Sprite::createWithSpriteFrameName("gradientBar.png");
		glow->setRotation(-90.f);
		glow->setAnchorPoint(Vec2(1.f, 0.5f));
		glow->setBlendFunc(BlendFunc::ADDITIVE);
		// the cap's length: 0.6 h clamped to [10, 50]
		float capLen = h * 0.6f;
		if (capLen <= 10.f) capLen = 10.f;
		if (capLen > 50.f) capLen = 50.f;
		const Size gs = glow->getContentSize();
		glow->setScaleX(capLen / gs.x);
		glow->setScaleY(w / gs.y);
		// the lighter tint: each channel c + (max - c) / 2 (r to 255, g to 235, b to 120)
		glow->setColor(Color32((uint8_t)(c.r + (255 - c.r) / 2), (uint8_t)(c.g + (235 - c.g) / 2),
		                       (uint8_t)(c.b + (120 - c.b) / 2)));
		glow->setOpacity(200);   // after setColor: the colour write resets the alpha
		glow->setPosition(Vec2(x, h + 35.f));
		parent->addChild(glow);
	}

	// FUN_00d97eb0 (0xc97eb0): the empty-bar mark at x: a black 16 x 8 box (opacity 110) at y 33.5 and a brown 13 x 5 box
	// (opacity 130) at y 35 (w is the column width, the marks are w - 2 and w - 5 wide); every fifth index (n > 0) gets its number
	void drawEmptyMark(float x, float w, Node* parent, int n)
	{
		auto* a = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
		a->setAnchorPoint(Vec2(0.5f, 0.f));
		const Size as = a->getContentSize();
		a->setScaleX((w - 2.f) / as.x);
		a->setScaleY(8.f / as.y);
		a->setColor(Color32(0, 0, 0));
		a->setOpacity(110);
		a->setPosition(Vec2(x, 33.5f));
		parent->addChild(a);

		auto* b = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
		b->setAnchorPoint(Vec2(0.5f, 0.f));
		const Size bs = b->getContentSize();
		b->setScaleX((w - 5.f) / bs.x);
		b->setScaleY(5.f / bs.y);
		b->setColor(Color32(83, 48, 23));
		b->setOpacity(130);
		b->setPosition(Vec2(x, 35.f));
		parent->addChild(b);

		if (n > 0 && n % 5 == 0)
		{
			auto* lbl = chatLabel(std::to_string(n));
			lbl->setScale(0.495f);
			lbl->setColor(Color32(0, 0, 0));
			lbl->setOpacity(200);
			lbl->setPosition(Vec2(x, 25.f));
			parent->addChild(lbl);
		}
	}

	// FUN_00d98588 (0xc98588): the "You" marker: a dashed vertical line at x from y 35 to top - 4 (black 1.5 with a green 0.5
	// core, 3 on / 3 off) and the "You" label above it at (x, top + 4); returns the label's half width + 1
	float drawYouMarker(float x, float top, Node* parent)
	{
		auto* grid = DrawNode::create();
		const float end = top - 4.f;
		if (end > 35.f)
		{
			float y = 35.f;
			do
			{
				grid->drawSegment(Vec2(x, y), Vec2(x, std::min(y + 3.f, end)), 1.5f, Color(0.f, 0.f, 0.f, 1.f));
				y += 6.f;
			} while (y < end);
			y = 35.f;
			do
			{
				grid->drawSegment(Vec2(x, y), Vec2(x, std::min(y + 3.f, end)), 0.5f, Color(0.f, 1.f, 0.f, 1.f));
				y += 6.f;
			} while (y < end);
		}
		parent->addChild(grid);

		auto* lbl = bigLabel("You", 0.32f);
		lbl->setPosition(Vec2(x, top + 4.f));
		parent->addChild(lbl, 5);
		return lbl->getContentSize().x * 0.32f * 0.5f + 1.f;
	}

	// the "You" line's hide pass (setSurvival): a value label is hidden when its x range overlaps the marker's x range
	// (the marker's half width is the value returned by drawYouMarker)
	void hideUnderYou(const std::vector<DhLabelEntry>& placed, float youX, float youHalf, float top)
	{
		for (const DhLabelEntry& e : placed)
		{
			const bool overlapX = !(youX <= e.x0 - 3.f || e.x1 + 3.f <= youX);
			const bool cond = (e.x0 < top && youHalf < e.x1);
			// the second test of GD's skip condition is not recovered
			const bool skip = !overlapX && cond && (0.5f <= e.y0);
			if (!skip) e.label->setVisible(false);
		}
	}
}

// DeathHistogram::create (0xc989c0)
DeathHistogram* DeathHistogram::create(const Size& size)
{
	auto* ret = new (std::nothrow) DeathHistogram();
	if (ret && ret->init(size))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

// DeathHistogram::init (0xc9883c): the size (+0x13c), the zero anchor, the grid (blend 0x302/0x303, z -1), the horizontal
// scroll layer of width w - 24 at x 22, and the axis node (z 2)
bool DeathHistogram::init(const Size& size)
{
	if (!Node::init()) return false;
	setContentSize(size);
	setAnchorPoint(Vec2(0.f, 0.f));

	_grid = DrawNode::create();
	_grid->setBlendFunc(BlendFunc::ALPHA_NON_PREMULTIPLIED);
	addChild(_grid, -1);

	_scroll = ScrollableContentLayer::create(Size(size.x - 22.f - 2.f, size.y));
	_scroll->setHorizontal(true);
	_scroll->setPosition(Vec2(22.f, 0.f));
	addChild(_scroll);

	_axis = Node::create();
	addChild(_axis, 2);
	return true;
}

// DeathHistogram::rebuildAxis (0xc98ac4)
void DeathHistogram::rebuildAxis(const std::string& axisText, int maxValue, float bottom, float height,
                                 const std::string& title)
{
	_grid->clear();
	_axis->removeAllChildren();

	const float centreX = (getContentSize().x - 22.f) * 0.5f + 22.f;
	auto* titleLbl = bigLabel(title, 0.26f);
	titleLbl->setColor(kAxisGold);
	titleLbl->setPosition(Vec2(centreX, 12.f));
	_axis->addChild(titleLbl);
	const float titleW = titleLbl->getContentSize().x;
	const float titleScale = titleLbl->getScale();

	auto* left = Sprite::createWithSpriteFrameName("edit_leftBtn_001.png");
	left->setScaleX(0.45f);
	left->setScaleY(0.315f);
	left->setColor(kAxisGold);
	left->setOpacity(100);
	left->setPosition(Vec2((centreX - titleW * titleScale * 0.5f) - 16.f, 12.f));
	_axis->addChild(left);

	auto* right = Sprite::createWithSpriteFrameName("edit_rightBtn_001.png");
	right->setScaleX(0.45f);
	right->setScaleY(0.315f);
	right->setColor(kAxisGold);
	right->setOpacity(100);
	right->setPosition(Vec2((centreX + titleW * titleScale * 0.5f) + 16.f, 12.f));
	_axis->addChild(right);

	_hitLeft = Rect(left->getPositionX() - 10.f, left->getPositionY() - 10.f, 20.f, 20.f);
	_hitRight = Rect(right->getPositionX() - 10.f, right->getPositionY() - 10.f, 20.f, 20.f);

	auto* axisLbl = bigLabel(axisText, 0.2f);
	axisLbl->setAnchorPoint(Vec2(0.f, 0.5f));
	axisLbl->setColor(kAxisGold);
	axisLbl->setPosition(Vec2(12.f, bottom + height + 19.f));
	_axis->addChild(axisLbl);

	// the axis line and the grid: colour A (1, 0.784, 0.47, 0.5) for the axis, colour B (..., 0.15) for the grid
	const Color colA(1.f, 0.784f, 0.47f, 0.5f);
	const Color colB(1.f, 0.784f, 0.47f, 0.15f);
	const float gridRight = getContentSize().x - 4.f;
	_grid->drawSegment(Vec2(22.f, bottom), Vec2(22.f, bottom + height + 6.f), 0.5f, colA);

	// the tick step: the table on max / 4 (1, 2, 5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000)
	int step;
	if (maxValue < 8)
	{
		step = 1;
	}
	else
	{
		const int q = maxValue >> 2;
		if (q == 2) step = 2;
		else if (q < 6) step = 5;
		else if (q < 11) step = 10;
		else if (q < 26) step = 25;
		else if (q < 51) step = 50;
		else if (q < 101) step = 100;
		else if (q < 251) step = 250;
		else if (q < 501) step = 500;
		else if (q < 1001) step = 1000;
		else if (q < 2501) step = 2500;
		else if (q <= 5000) step = 5000;
		else step = 10000;
	}
	if (maxValue < 0) return;

	// the baseline (colour A), then each tick: its label at the previous tick's height, the dashed grid at the new one
	float y = bottom + height * (0.f / (float)maxValue);
	_grid->drawSegment(Vec2(22.f, y), Vec2(gridRight, y), 0.5f, colA);
	int value = 0;
	std::string text = std::to_string(value);
	for (;;)
	{
		value += step;
		auto* lbl = chatLabel(text);
		lbl->setAnchorPoint(Vec2(1.f, 0.5f));
		lbl->setScale(0.55f);
		lbl->setColor(kAxisGold);
		lbl->setPosition(Vec2(18.f, y));
		_axis->addChild(lbl);
		if (maxValue < value) return;

		y = bottom + height * ((float)value / (float)maxValue);
		if (25.f < gridRight)
		{
			float x = 25.f;
			do
			{
				_grid->drawSegment(Vec2(x, y), Vec2(std::min(x + 2.f, gridRight), y), 0.5f, colB);
				x += 5.f;
			} while (x < gridRight);
		}
		if (value < 1000)
		{
			text = std::to_string(value);
		}
		else if (value % 1000 == 0)
		{
			text = std::to_string(value / 1000) + "k";
		}
		else
		{
			text = std::to_string(value / 1000) + "." + std::to_string((value % 1000) / 100) + "k";
		}
	}
}

// DeathHistogram::persistScroll (0xc992f8)
void DeathHistogram::persistScroll(const std::string& key)
{
	if (_scroll) _scroll->persistScrollOffset(key);
}

// DeathHistogram::restoreScroll (0xc99308)
bool DeathHistogram::restoreScroll(const std::string& key)
{
	if (!_scroll) return false;
	return _scroll->restoreScrollOffset(key);
}

// DeathHistogram::handleTouchBegan (0xc9931c): the arrow hit rects first (left: scroll to 0, right: scroll to 1e9), else
// the scroll layer's drag
void DeathHistogram::handleTouchBegan(const Vec2& p)
{
	if (!_scroll) return;
	const Vec2 local = convertToNodeSpace(p);
	if (_hitLeft.containsPoint(local))
	{
		_scroll->scrollTo(0.f);
		return;
	}
	if (_hitRight.containsPoint(local))
	{
		_scroll->scrollTo(1000000000.f);
		return;
	}
	_scroll->handleTouchBegan(p);
}

// DeathHistogram::handleTouchMoved (0xc9940c): the scroll layer's drag
void DeathHistogram::handleTouchMoved(const Vec2& p)
{
	if (_scroll) _scroll->handleTouchMoved(p);
}

// DeathHistogram::handleTouchEnded (0xc9941c): the scroll layer's release
void DeathHistogram::handleTouchEnded(const Vec2& p)
{
	if (_scroll) _scroll->handleTouchEnded(p);
}

// DeathHistogram::setProgression (0xc9942c): one bar per session (bests, clamped to 0..100 and drawn on the axis of
// BEST %), a percent label above it, and the date (or session number) below
void DeathHistogram::setProgression(const std::vector<int>& bests, const std::vector<int>& starts,
                                    const std::vector<int>& numbers)
{
	Node* content = _scroll->_content;
	content->removeAllChildren();

	const int n = (int)bests.size();
	if (n == 0)
	{
		_grid->clear();
		_axis->removeAllChildren();
		_hitLeft = Rect(0.f, 0.f, 0.f, 0.f);
		_hitRight = Rect(0.f, 0.f, 0.f, 0.f);
		auto* lbl = chatLabel("No sessions yet.");
		lbl->setScale(0.6f);
		lbl->setColor(kGrey);
		lbl->setPosition(Vec2(_scroll->_viewSize.x * 0.5f, getContentSize().y * 0.5f));
		content->addChild(lbl);
		_scroll->setContentHeight(getContentSize().x);
		_scroll->scrollTo(0.f);
		return;
	}

	float area = (getContentSize().y - 32.f) - 36.f;
	if (area < 10.f) area = 10.f;

	// the axis maximum: the largest best, with a headroom of a quarter, rounded to the table (10..100)
	int mx = 0;
	for (int v : bests)
		if (mx < v) mx = v;
	int axisMax = 100;
	if (mx < 100)
	{
		const int t = mx + 3;
		const int q = mx + (t >> 2);
		if (q < 11) axisMax = 10;
		else if (q < 16) axisMax = 15;
		else if (q < 21) axisMax = 20;
		else if (q < 26) axisMax = 25;
		else if (q < 31) axisMax = 30;
		else if (q < 41) axisMax = 40;
		else if (q < 51) axisMax = 50;
		else if (q < 61) axisMax = 60;
		else axisMax = (q > 75) ? 100 : 75;
	}
	rebuildAxis("BEST %", axisMax, 32.f, area, "SESSIONS");

	for (int i = 0; i < n; ++i)
	{
		int v = bests[i];
		float fv;
		if (v < 100)
		{
			if (v < 0) v = 0;
			fv = (float)v;
		}
		else
		{
			v = 100;
			fv = 100.f;
		}
		float h = area * (fv / (float)axisMax) - 4.f;
		if (h < 3.f) h = 3.f;
		const float x = (float)i * 31.f + 15.5f;

		drawBar(x, 21.f, h, content, rampColor(1.f - fv / (float)axisMax));

		auto* pct = bigLabel(std::to_string(v) + "%", 0.26f);
		pct->setPosition(Vec2(x, h + 35.f + 8.f));
		content->addChild(pct);

		std::string text;
		if (i < (int)starts.size() && starts[i] > 0)
		{
			const std::time_t t = (std::time_t)starts[i];
			const std::tm* tmv = std::localtime(&t);
			char buf[16] = {0};
			if (tmv) std::strftime(buf, sizeof(buf), "%m/%d", tmv);
			text = buf;
		}
		if (text.empty()) text = std::to_string(i < (int)numbers.size() ? numbers[i] : i + 1);

		auto* lbl = chatLabel(text);
		lbl->setScale(0.45f);
		lbl->setColor(kAxisGold);
		lbl->setPosition(Vec2(x, 24.f));
		content->addChild(lbl);
	}

	const float total = (float)n * 31.f + 10.f;
	float extent = total;
	if (total < _scroll->_viewSize.x) extent = _scroll->_viewSize.x;
	_scroll->setContentHeight(extent);
	_scroll->scrollTo(total);
}

// DeathHistogram::setSurvival (0xc99c9c)
void DeathHistogram::setSurvival(const std::vector<int>& surv, bool columns10, bool resetScroll, int best)
{
	Node* content = _scroll->_content;
	const float keptOffset = _scroll->_scrollOffset;   // +0x1b4 at entry (kept on a reset)
	content->removeAllChildren();

	float area = (getContentSize().y - 32.f) - 36.f;
	if (area < 10.f) area = 10.f;
	rebuildAxis("REACHED %", 100, 32.f, area, "PROGRESS (%)");

	const int size = (int)surv.size();
	std::vector<DhLabelEntry> placed;
	float youX = 0.f;
	float top = area + 35.f;

	if (columns10)
	{
		// 11 columns, one per 10 percent
		const float viewW = _scroll->_viewSize.x;
		const float colW = (viewW - 6.f) / 11.f;
		for (int k = 0; k < 11; ++k)
		{
			const int n = k * 10;
			const float x = colW * 0.5f + colW * (float)k;
			if (n < size && surv[n] > 0)
			{
				const int v = surv[n];
				float h = area * ((float)v / 100.f) - 4.f;
				if (h < 3.f) h = 3.f;
				const Color32 c = (n == 100) ? kTopGreen : rampColor(1.f - (float)v / 100.f);
				drawBar(x, colW - 10.f, h, content, c);

				auto* lbl = bigLabel(std::to_string(v), 0.32f);
				addBarLabel(content, lbl, x, h + 35.f + 8.f, 0.32f, placed);

				auto* idx = chatLabel(std::to_string(n));
				idx->setScale(0.55f);
				idx->setColor(kAxisGold);
				idx->setPosition(Vec2(x, 25.f));
				content->addChild(idx);
			}
			else
			{
				drawEmptyMark(x, colW, content, n);
			}
		}

		if (best > 0)
		{
			youX = colW * 0.5f + colW * ((float)best / 10.f);
			top = area + 35.f;
			const float youHalf = drawYouMarker(youX, top, content);
			hideUnderYou(placed, youX, youHalf, top);
		}
		_scroll->setContentHeight(viewW);
		_scroll->scrollTo(0.f);
		return;
	}

	// 101 columns, one per percent (18 px apart, the first at x 12)
	for (int i = 0; i <= 100; ++i)
	{
		if (size <= i) break;
		const int v = surv[i];
		const float x = (float)i * 18.f + 3.f + 9.f;
		if (v < 1)
		{
			drawEmptyMark(x, 18.f, content, i);
			continue;
		}
		float h = area * ((float)v / 100.f) - 4.f;
		if (h < 3.f) h = 3.f;
		const Color32 c = (i < 100) ? rampColor(1.f - (float)v / 100.f) : kTopGreen;
		drawBar(x, 13.f, h, content, c);

		const std::string text = abbreviated(v);
		auto* lbl = bigLabel(text, barLabelScale(text, 0.32f));
		addBarLabel(content, lbl, x, h + 35.f + 8.f, barLabelScale(text, 0.32f), placed);

		auto* idx = chatLabel(std::to_string(i));
		idx->setScale(0.495f);
		idx->setColor(kAxisGold);
		idx->setPosition(Vec2(x, 25.f));
		content->addChild(idx);
	}

	if (best > 0)
	{
		youX = ((float)best + 0.5f) * 18.f + 3.f;
		top = area + 35.f;
		const float youHalf = drawYouMarker(youX, top, content);
		hideUnderYou(placed, youX, youHalf, top);
	}
	_scroll->setContentHeight(1831.f);
	if (!resetScroll)
	{
		const float viewW = _scroll->_viewSize.x;
		float off = 0.f;
		if (best >= 1 && youX > viewW - 30.f) off = youX - viewW * 0.5f;
		_scroll->scrollTo(off);
	}
	else
	{
		_scroll->scrollTo(keptOffset);
	}
}

// DeathHistogram::setData (0xc9aa04): the death counts per percent (or the rate axis), with the sliding-window auto scroll
// (unless the 0199 option is set) to the densest stretch
void DeathHistogram::setData(const std::vector<int>& counts, int best, bool isRate, bool resetScroll, bool newBest)
{
	_best = best;
	Node* content = _scroll->_content;
	const float keptOffset = _scroll->_scrollOffset;
	content->removeAllChildren();

	const int size = (int)counts.size();
	int axisMax;
	float area = (getContentSize().y - 32.f) - 36.f;
	const char* axisText;
	if (isRate)
	{
		axisMax = 100;
		axisText = "RATE %";
	}
	else
	{
		axisMax = 1;
		for (int v : counts)
			if (axisMax < v) axisMax = v;
		axisText = "DEATHS";
	}
	if (area < 10.f) area = 10.f;
	rebuildAxis(axisText, axisMax, 32.f, area, "PROGRESS (%)");

	std::vector<DhLabelEntry> placed;
	for (int i = 0; i <= 100; ++i)
	{
		if (size <= i) break;
		const int v = counts[i];
		const float x = (float)i * 18.f + 3.f + 9.f;
		if (v < 1)
		{
			drawEmptyMark(x, 18.f, content, i);
			continue;
		}
		float h = area * ((float)v / (float)axisMax) - 4.f;
		if (h < 3.f) h = 3.f;
		// the colour follows the percent of the axis (the colour fraction 1 - v / max is the inferred argument, see the report)
		const Color32 c = (i == 100) ? kTopGreen : rampColor(1.f - (float)v / (float)axisMax);
		drawBar(x, 13.f, h, content, c);

		const std::string text = abbreviated(v);
		const float scale = barLabelScale(text, 0.32f);
		auto* lbl = bigLabel(text, scale);
		addBarLabel(content, lbl, x, h + 35.f + 8.f, scale, placed);

		auto* idx = chatLabel(std::to_string(i));
		idx->setScale(0.55f);   // inferred: the decode of this call lost its scale argument
		idx->setColor(kAxisGold);
		idx->setPosition(Vec2(x, 25.f));
		content->addChild(idx);
	}

	_scroll->setContentHeight(1831.f);
	if (resetScroll)
	{
		_scroll->scrollTo(keptOffset);
		return;
	}
	if (best > 0 && newBest)
	{
		_scroll->scrollTo(((float)best + 0.5f) * 18.f + 3.f - _scroll->_viewSize.x * 0.5f);
		return;
	}

	float target = 0.f;
	if (!GameManager::getInstance()->getGameVariable("0199"))
	{
		// the densest window of width w / 18 columns, centred
		const float viewW = _scroll->_viewSize.x;
		int iw = (int)(viewW / 18.f);
		int firstEnd;
		if (iw < 1)
		{
			firstEnd = 0;
			iw = 1;
		}
		else
		{
			firstEnd = iw - 1;
		}
		long long sum = 0;
		long long bestSum = -1;
		int bestStart = 0;
		for (int i = 0; i <= 100; ++i)
		{
			const int start = i - iw + 1;
			sum += (i < size) ? counts[i] : 0;
			if (iw <= i) sum -= (i - iw < size) ? counts[i - iw] : 0;
			if (firstEnd <= i && bestSum < sum)
			{
				bestSum = sum;
				bestStart = start;
			}
		}
		if (bestSum >= 1)
			target = (((float)bestStart + (float)iw * 0.5f) * 18.f + 3.f) - viewW * 0.5f;
	}
	_scroll->scrollTo(target);
}

// DeathHistogram::setAttemptLine (Android 0xc9b30c): reached % per attempt as a grey curve, the running best dashed;
// more than 400 attempts are grouped (n + 399) / 400 to a column, a grouped column draws its min..max as a stroke
void DeathHistogram::setAttemptLine(const std::vector<int>& deaths, const std::vector<int>& maxes, Color32 color,
                                    int prevBest, Color32 bestColor, bool resetScroll)
{
	Node* content = _scroll->_content;
	const float keptOffset = _scroll->_scrollOffset;
	content->removeAllChildren();

	const int n = (int)deaths.size();
	if (n == 0 || (int)maxes.size() < n)
	{
		_grid->clear();
		_axis->removeAllChildren();
		_hitRight = Rect(0.f, 0.f, 0.f, 0.f);
		_hitLeft = Rect(0.f, 0.f, 0.f, 0.f);
		auto* lbl = chatLabel("No attempts yet.");
		lbl->setScale(0.6f);
		lbl->setColor(kGrey);
		lbl->setPosition(Vec2(_scroll->_viewSize.x * 0.5f, getContentSize().y * 0.5f));
		content->addChild(lbl);
		_scroll->setContentHeight(getContentSize().x);
		_scroll->scrollTo(0.f);
		return;
	}

	float area = (getContentSize().y - 32.f) - 36.f;
	if (area < 10.f) area = 10.f;

	// the axis maximum: the first of 10 15 20 25 30 40 50 60 75 at or above last max + (last max + 3) / 4, else 100
	const int lastMax = maxes[n - 1];
	int axisMax = 100;
	if (lastMax < 100)
	{
		static const int kSteps[] = {10, 15, 20, 25, 30, 40, 50, 60, 75, 100};
		const int q = lastMax + (lastMax + 3) / 4;
		for (int v : kSteps)
			if (q <= v) { axisMax = v; break; }
	}
	rebuildAxis("REACHED %", axisMax, 32.f, area, "ATTEMPTS");
	auto clampPct = [&](int v) { return v < 0 ? 0 : std::min(v, axisMax); };

	// the columns: a group of at most `group` attempts, ended early by an attempt that raised the best
	const int group = std::max(1, (n + 399) / 400);
	std::vector<int> gMin, gMax, gBest, gEnd;
	int prevMax = -1;
	for (int i = 0; i < n;)
	{
		const int start = i;
		int lo = clampPct(deaths[i]), hi = lo;
		do
		{
			const int v = clampPct(deaths[i]);
			lo = std::min(lo, v);
			hi = std::max(hi, v);
			++i;
		} while (maxes[i - 1] <= prevMax && i < n && i - start < group);
		gMin.push_back(lo);
		gMax.push_back(hi);
		gBest.push_back(clampPct(maxes[i - 1]));
		gEnd.push_back(i);
		prevMax = maxes[i - 1];
	}
	const int m = (int)gBest.size();
	const float viewW = _scroll->_viewSize.x;
	float step = viewW / (float)m;
	step = step < 4.f ? 4.f : (step > 30.f ? 30.f : step);
	auto xOf = [&](int g) { return (float)g * step + step * 0.5f; };
	auto yOf = [&](int v) { return ((float)v / (float)axisMax) * area + 32.f; };

	auto* dn = DrawNode::create();
	dn->setBlendFunc(BlendFunc::ALPHA_NON_PREMULTIPLIED);   // (0x302, 0x303)
	content->addChild(dn);
	const Color grey(0.62f, 0.62f, 0.62f, 0.5f);
	const Color lineCol(color.r / 255.f, color.g / 255.f, color.b / 255.f, 1.f);
	const Color bestCol(bestColor.r / 255.f, bestColor.g / 255.f, bestColor.b / 255.f, 1.f);

	// the attempts: grouped -> a min..max stroke and a dot at the max; else a polyline with dots of 1.5
	if (m < n)
	{
		for (int g = 0; g < m; g++)
		{
			const float x = xOf(g), yMax = yOf(gMax[g]), yMin = yOf(gMin[g]);
			if (yMin + 0.5f < yMax) dn->drawSegment(Vec2(x, yMin), Vec2(x, yMax), 0.75f, grey);
			dn->drawDot(Vec2(x, yMax), 1.f, grey);
		}
	}
	else
	{
		for (int g = 0; g < m; g++)
		{
			const float y = yOf(gMax[g]);
			if (g > 0) dn->drawSegment(Vec2(xOf(g - 1), yOf(gMax[g - 1])), Vec2(xOf(g), y), 0.75f, grey);
			dn->drawDot(Vec2(xOf(g), y), 1.5f, grey);
		}
	}

	// the last group that reached the running best
	int lastBest = 0;
	for (int g = 0; g < m; g++)
		if (gMax[g] >= gBest[g]) lastBest = g;

	// dashes of 3 every 9 along the best line (the phase runs on across the segments)
	float phase = 0.f;
	auto dashed = [&](Vec2 a, Vec2 b, const Color& c) {
		const Vec2 d = b - a;
		const float len = d.length();
		if (!(len > 0.f)) return;
		const Vec2 u = d / len;
		for (float t = 0.f; t < len;)
		{
			float seg = phase < 3.f ? 3.f - phase : 9.f - phase;
			seg = std::min(seg, len - t);
			if (phase < 3.f) dn->drawSegment(a + u * t, a + u * (t + seg), 0.75f, c);
			t += seg;
			phase += seg;
			if (phase >= 9.f) phase = 0.f;
		}
	};
	for (int g = 1; g <= lastBest; g++) dashed(Vec2(xOf(g - 1), yOf(gBest[g - 1])), Vec2(xOf(g), yOf(gBest[g])), lineCol);
	if (lastBest < m - 1)
	{
		const Color faint(lineCol.r, lineCol.g, lineCol.b, 0.45f);
		const float y = yOf(gBest[lastBest]);
		dashed(Vec2(xOf(lastBest), y), Vec2(xOf(m - 1), y), faint);
	}

	// a 4 x 4 square on each group that raised the best (and on any that reached the final best)
	const int finalBest = gBest[m - 1];
	if (finalBest > 0)
		for (int g = 0; g < m; g++)
		{
			int v = finalBest;
			const bool raised = g == 0 ? gBest[0] > 0 : gBest[g] > gBest[g - 1];
			if (!(finalBest <= gMax[g]))
			{
				if (!raised) continue;
				v = gBest[g];
			}
			const Color& c = v <= prevBest ? lineCol : bestCol;
			const float x = xOf(g), y = yOf(v);
			const Vec2 quad[4] = {Vec2(x - 2.f, y - 2.f), Vec2(x + 2.f, y - 2.f), Vec2(x + 2.f, y + 2.f), Vec2(x - 2.f, y + 2.f)};
			dn->drawPolygon(quad, 4, c, 0.f, c);
		}

	// "%i%%" of the final best (bigFont 0.32, bestColor above prevBest) over the last best group, kept inside the curve,
	// then the earlier bests above prevBest right to left while they fit 3 left of the label before
	const int topPct = maxes[n - 1];
	auto* top = bigLabel(fmt::format("{}%", topPct), 0.32f);
	top->setColor(topPct > prevBest ? bestColor : color);
	const float topHalf = top->getContentSize().width * top->getScale() * 0.5f;
	float tx = std::min(xOf(lastBest), ((float)m * step - topHalf) - 2.f);
	tx = std::max(tx, topHalf);
	top->setPosition(Vec2(tx, yOf(clampPct(topPct)) + 9.f));
	content->addChild(top);
	float leftEdge = tx - topHalf;
	for (int g = lastBest - 1; g >= 0; g--)
	{
		const bool raised = g == 0 ? gBest[0] > 0 : gBest[g] > gBest[g - 1];
		if (!raised || gBest[g] <= prevBest) continue;
		auto* lbl = bigLabel(fmt::format("{}%", gBest[g]), 0.32f);
		lbl->setColor(bestColor);
		const float half = lbl->getContentSize().width * lbl->getScale() * 0.5f;
		const float x = xOf(g);
		if (half + x <= leftEdge - 3.f)
		{
			lbl->setPosition(Vec2(x, yOf(gBest[g]) + 9.f));
			content->addChild(lbl);
			leftEdge = x - half;
		}
	}

	// the attempt count at every 5th group's end (chatFont 0.45, black at opacity 200) at y 25, at least 4 apart
	float lastRight = -1e9f;
	for (int g = 4; g < m; g += 5)
	{
		auto* lbl = chatLabel(std::to_string(gEnd[g]));
		lbl->setScale(0.45f);
		lbl->setColor(Color32(0, 0, 0));
		lbl->setOpacity(200);
		const float half = lbl->getContentSize().width * lbl->getScale() * 0.5f;
		const float x = xOf(g);
		if (lastRight + 4.f <= x - half)
		{
			lbl->setPosition(Vec2(x, 25.f));
			content->addChild(lbl);
			lastRight = x + half;
		}
	}

	// the content is the curve's width (at least the view); the scroll keeps its offset or goes to the end
	const float width = (float)m * step;
	_scroll->setContentHeight(std::max(width, viewW));
	_scroll->scrollTo(resetScroll ? keptOffset : width);
}
