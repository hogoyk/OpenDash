#include "DeathMarkerLayer.h"

#include "GameManager.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/rand.h"

#include <algorithm>
#include <climits>
#include <cmath>

#include <fmt/format.h>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Animation.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

namespace
{
constexpr int kBgTag = 91;      // 0x5b the label's background (square02d)
constexpr int kStarBoxTag = 92; // 0x5c the global badge's star box
constexpr int kCountTag = 93;   // 0x5d the local label's count

// GD's 240-unit marker sections (DAT 240): key = (int)(x / 240) << 16 | (int)(y / 240)
uint32_t sectionKey(int sx, int sy) { return (uint32_t)sy | ((uint32_t)sx << 16); }

ui::Scale9Sprite* scale9(const char* file)
{
	// CCScale9Sprite::create(file): the whole 80x80 texture, centre-third insets
	return ui::Scale9Sprite::create(GameToolbox::getTextureString(file), Rect(0.f, 0.f, 80.f, 80.f));
}

Label* bigFont(const std::string& text)
{
	return Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), text);
}

// FUN_00d9d338: the label's rect for the collision pass - the background (tag 91, and the star box 92 above it) in the
// node's half-scale frame (the node is anchored (0.5, 0) and scaled 0.5)
Rect labelRect(Node* label)
{
	const Size size = label->getContentSize();
	float minX = 0.f, maxX = size.width, minY = 0.f, maxY = 0.f;
	if (Node* bg = label->getChildByTag(kBgTag))
	{
		const float bw = bg->getContentSize().width * bg->getScaleX() * 0.5f;
		const float bh = bg->getContentSize().height * bg->getScaleY() * 0.5f;
		minX = bg->getPositionX() - bw;
		maxX = bg->getPositionX() + bw;
		minY = bg->getPositionY() - bh;
		maxY = bg->getPositionY() + bh;
		if (Node* box = label->getChildByTag(kStarBoxTag))
		{
			const float top = box->getPositionY() + box->getContentSize().height * box->getScaleY() * 0.5f;
			if (maxY < top) maxY = top;
		}
	}
	return Rect(label->getPositionX() + (minX - size.width * 0.5f) * 0.5f, label->getPositionY() + minY * 0.5f,
				(maxX - minX) * 0.5f, (maxY - minY) * 0.5f);
}
}

DeathMarkerLayer* DeathMarkerLayer::create(const std::vector<int>& cells, Color32 color, bool global, bool animate,
										   const Rect& rect, int deathX, int deathY, float durMin, float durMax,
										   float window, int sound, int stride, Node* container, bool coloredIcons,
										   bool flipped)
{
	auto* l = new DeathMarkerLayer();
	if (l->init(cells, color, global, animate, rect, deathX, deathY, durMin, durMax, window, sound, stride, container,
				coloredIcons, flipped))
	{
		l->autorelease();
		return l;
	}
	delete l;
	return nullptr;
}

DeathMarkerLayer::~DeathMarkerLayer()
{
	if (_container)
	{
		_container->removeFromParent();
		_container->release();
	}
	for (DMCell& c : _cells)
	{
		if (c.marker) c.marker->cleanup();
		if (c.label) c.label->cleanup();
		if (c.marker) c.marker->release();
		if (c.label) c.label->release();
	}
}

bool DeathMarkerLayer::badgeWorthy(const DMCell& c)
{
	return c.stars > 0 || c.a > 0 || c.b > 0;
}

bool DeathMarkerLayer::labeled(const DMCell& c) const
{
	return _global ? badgeWorthy(c) : c.labelCount > 2;
}

float DeathMarkerLayer::timescale()
{
	const int v = GameManager::getInstance()->getIntGameVariable("0211");
	return v > 0 ? (float)v / 100.f : 1.f;
}

// EditorSFXManager::playAction: OpenDash has no EditorSFXManager (no marker sounds bound) - nothing to play
void DeathMarkerLayer::playMarkerSound() {}
void DeathMarkerLayer::playPendingLabelSound() {}

void DeathMarkerLayer::queueDeathLabelSound(int action)
{
	if (action <= 0) return;
	_pendingSound = action;
	runAction(Sequence::create(DelayTime::create(_timescale * 0.3f), CallFunc::create([this]() { playPendingLabelSound(); }),
							   nullptr));
}

void DeathMarkerLayer::setLabelsVisible(bool visible)
{
	if (_container) _container->setVisible(visible);
}

void DeathMarkerLayer::setFlipped(bool flipped)
{
	if (_flipped == flipped) return;
	_flipped = flipped;
	if (!_container) return;
	for (Node* n : _container->getChildren())
		n->setScaleX(flipped ? -0.5f : 0.5f);
}

void DeathMarkerLayer::tickDeathCountLabel()
{
	if (_selected < 0) return;
	DMCell& c = _cells[_selected];
	if (!c.label) return;
	auto* count = dynamic_cast<Label*>(c.label->getChildByTag(kCountTag));
	if (!count) return;
	count->setString(fmt::format("{}", c.labelCount));
	count->runAction(Sequence::create(ScaleTo::create(0.1f, 1.3f), ScaleTo::create(0.15f, 1.f), nullptr));
}

void DeathMarkerLayer::buildCell(DMCell& c)
{
	auto* bg = Sprite::createWithSpriteFrameName("deathMarker_bg_001.png");
	if (!bg) return;
	bg->setAnchorPoint(Vec2(0.5f, 0.f));
	bg->setPosition(c.pos.x, c.pos.y - 5.f);
	bg->setScale(c.scale);
	if (auto* icon = Sprite::createWithSpriteFrameName(_global ? "deathMarker_red_global_001.png" : "deathMarker_x_white_001.png"))
	{
		icon->setPosition(bg->getContentSize().width * 0.5f, bg->getContentSize().height * 0.5f);
		if (!_global) icon->setColor(_color);
		bg->addChild(icon);
	}
	bg->retain();
	c.marker = bg;
	if (!labeled(c)) return;

	auto* node = Node::create();
	node->setAnchorPoint(Vec2(0.5f, 0.f));
	node->setPosition(c.labelX, c.labelY + (_global ? 14.f : 4.f));
	node->setScale(0.5f);
	if (!_global)
	{
		// the selected cluster counts up to its real total when the reveal reaches it (tickDeathCountLabel)
		const int idx = (int)(&c - _cells.data());
		const int shown = (_animate && _selected == idx) ? c.labelCount - (c.labelCount > 1 ? 1 : 0) : c.labelCount;
		auto* label = bigFont(fmt::format("{}", shown));
		label->setTag(kCountTag);
		label->setColor(Color32(255, 255, 255));
		const Size ls = label->getContentSize();
		const Size ns(ls.width + 14.f, ls.height + 6.f);
		node->setContentSize(ns);
		auto* back = scale9("square02d_001.png");
		back->setContentSize(Size(ns.width * 1.1f, ns.height * 1.1f));
		back->setPosition(ns.width * 0.5f, ns.height * 0.5f - 2.f);
		back->setColor(_color);
		back->setTag(kBgTag);
		node->addChild(back, 0);
		label->setAnchorPoint(Vec2(0.5f, 0.5f));
		label->setPosition(ns.width * 0.5f, ns.height * 0.5f);
		node->addChild(label, 1);
	}
	else
	{
		auto pctOf = [](int v) { return v < 1 ? 0 : (v > 14 ? (v + 5) / 10 : 1); };
		auto* l1 = bigFont(fmt::format("{}%", pctOf(c.a)));
		auto* l2 = bigFont(fmt::format("{}%", pctOf(c.b)));
		const float f = 0.8f;
		l1->setScale(f);
		l2->setScale(f);
		const float h = l1->getContentSize().height * f;
		const float w1 = l1->getContentSize().width;
		const float w2 = l2->getContentSize().width;
		auto* skull = Sprite::createWithSpriteFrameName(_coloredIcons ? "death_skullIcon_001.png" : "death_skullIconGray_001.png");
		auto* wall = Sprite::createWithSpriteFrameName(_coloredIcons ? "death_wallIcon_001.png" : "death_wallIconGray_001.png");
		skull->setScale(h * 1.15f / skull->getContentSize().height);
		wall->setScale(h / wall->getContentSize().height);
		const float sw = skull->getContentSize().width * skull->getScale();
		const float ww = wall->getContentSize().width * wall->getScale();
		const float W = sw + 8.f + 3.f + w1 * f + 14.f + ww + 3.f + w2 * f + 8.f;
		node->setContentSize(Size(W, h + 6.f));
		auto* back = scale9("square02d_001.png");
		back->setContentSize(Size(W * 0.95f * 1.1f, (l1->getContentSize().height + 6.f) * 1.1f));
		const float cy = (h + 6.f) * 0.5f;
		const float cx = W * 0.5f;
		back->setPosition(cx, cy);
		back->setColor(Color32(185, 0, 0));
		back->setTag(kBgTag);
		auto* outline = scale9("square02b_001.png");
		outline->setContentSize(Size(back->getContentSize().width + 4.f, back->getContentSize().height + 4.f));
		outline->setPosition(back->getPosition());
		node->addChild(outline, 0);
		node->addChild(back, 1);
		skull->setAnchorPoint(Vec2(0.f, 0.5f));
		skull->setPosition(7.5f, cy + 0.5f);
		node->addChild(skull, 2);
		const float x1 = sw + 3.f + 8.f;
		l1->setAnchorPoint(Vec2(0.f, 0.5f));
		l1->setPosition(x1, cy + 0.75f);
		node->addChild(l1, 2);
		const float x2 = w1 * f + 14.f + x1;
		const float wallX = x2 - 2.5f;
		wall->setAnchorPoint(Vec2(0.f, 0.5f));
		wall->setPosition(wallX, cy);
		node->addChild(wall, 2);
		l2->setAnchorPoint(Vec2(0.f, 0.5f));
		l2->setPosition(ww + 3.f + x2, cy + 0.75f);
		node->addChild(l2, 2);

		// a skull / wall value: the icon glows (1) or glows and burns with the dash fire (2)
		for (int k = 0; k < 2; k++)
		{
			const int v = k == 0 ? c.skull : c.wall;
			if (v <= 0) continue;
			Sprite* icon = k == 0 ? skull : wall;
			const float gx = k == 0 ? sw * 0.5f + 7.5f : wallX + ww * 0.5f;
			if (auto* glow = Sprite::createWithSpriteFrameName(k == 0 ? "death_skullIcon_glow_001.png" : "death_wallIcon_glow_001.png"))
			{
				glow->setBlendFunc(BlendFunc::ADDITIVE);
				glow->setColor(Color32(255, 255, _coloredIcons ? 0 : 255));
				glow->setScale(icon->getScale());
				glow->setPosition(gx, cy);
				node->addChild(glow, 3);
			}
			if (v == 1) continue;
			for (int pass = 0; pass < 2; pass++)
			{
				const char* prefix = pass == 0 ? "playerDash2_" : "playerDash2_outline_";
				auto* fire = Sprite::createWithSpriteFrameName(fmt::format("{}001.png", prefix));
				if (!fire) continue;
				Vector<SpriteFrame*> frames;
				for (int i = 1; i <= 12; i++)
					if (auto* fr = SpriteFrameCache::getInstance()->getSpriteFrameByName(fmt::format("{}{:03d}.png", prefix, i)))
						frames.pushBack(fr);
				fire->runAction(RepeatForever::create(Animate::create(Animation::createWithSpriteFrames(frames, 0.07f))));
				fire->setRotation(90.f);
				fire->setScaleX(0.46f);
				fire->setScaleY(f);
				fire->setPosition(gx, cy - 4.f);
				if (pass == 1)
				{
					fire->setBlendFunc(BlendFunc::ADDITIVE);
					fire->setColor(Color32(255, 165, 0));
				}
				else
					fire->setColor(Color32(255, 64, 0));
				node->addChild(fire, 1);
			}
		}

		// the level's stars over the badge: five star icons (the earned ones lit) in a black box
		if (c.stars > 0)
		{
			auto* star = Sprite::createWithSpriteFrameName("GJ_starsIcon_001.png");
			float sh = h * 0.6f * 1.1f;
			const float sScale = sh / star->getContentSize().height;
			const float sw1 = sScale * star->getContentSize().width;
			sh = sh + 13.2f;
			const float top = cy + back->getContentSize().height * 0.5f;
			auto* box = scale9("square04_001.png");
			const float bw = (sw1 * 5.f + 11.f + 17.6f) * 1.05f * 1.2f * 0.9f;
			box->setContentSize(Size(bw + bw, sh + sh + sh + sh));
			box->setScale(0.5f);
			box->setColor(Color32(0, 0, 0));
			box->setPosition(cx, (top - 6.f) - 2.f);
			box->setTag(kStarBoxTag);
			auto* boxOutline = scale9("square04_001.png");
			boxOutline->setContentSize(Size(box->getContentSize().width + 8.f, box->getContentSize().height + 8.f));
			boxOutline->setScale(0.5f);
			boxOutline->setPosition(box->getPosition());
			node->addChild(boxOutline, 0);
			node->addChild(box, 0);
			for (int i = 0; i < 5;)
			{
				star->setScale(sScale);
				star->setAnchorPoint(Vec2(0.f, 0.5f));
				star->setPosition((cx - (17.6f + sw1 * 5.f) * 0.5f) + (sw1 + 4.4f) * (float)i, (top + (sh - 6.f) * 0.5f) - 3.f);
				node->addChild(star, 0);
				if (++i == 5) break;
				star = Sprite::createWithSpriteFrameName(i < c.stars ? "GJ_starsIcon_001.png" : "GJ_starsIcon_gray_001.png");
			}
		}
	}
	node->retain();
	c.label = node;
}

void DeathMarkerLayer::mountSection(uint32_t key)
{
	auto it = _sections.find(key);
	if (it == _sections.end() || it->second.empty()) return;
	bool any = false;
	for (int idx : it->second)
	{
		DMCell& c = _cells[idx];
		if (!c.marker) buildCell(c);
		if (c.marker) _batch->addChild(c.marker, c.priority == 4 ? 1 : 0);
		if (c.label)
		{
			c.label->setScaleX(_flipped ? -0.5f : 0.5f);
			any = true;
			_container->addChild(c.label);
		}
	}
	if (any) resolveBadgeCollisions();
}

void DeathMarkerLayer::unmountSection(uint32_t key)
{
	auto it = _sections.find(key);
	if (it == _sections.end()) return;
	for (int idx : it->second)
	{
		DMCell& c = _cells[idx];
		if (c.marker) _batch->removeChild(c.marker, false);
		if (c.label) _container->removeChild(c.label, false);
	}
}

// Labels of every marker layer sharing the container node (the local and the global one) are pushed up out of each
// other, up to 8 passes; a global label always yields to a local one
void DeathMarkerLayer::resolveBadgeCollisions()
{
	Node* parent = _container->getParent();
	if (!parent || parent == this || parent->getChildren().empty()) return;
	std::vector<Node*> labels;
	std::vector<bool> isGlobal;
	for (Node* group : parent->getChildren())
	{
		const bool g = group != _container ? !_global : _global;
		for (Node* l : group->getChildren())
		{
			labels.push_back(l);
			isGlobal.push_back(g);
		}
	}
	bool moved;
	int pass = 0;
	do
	{
		moved = false;
		for (size_t i = 0; i + 1 < labels.size(); i++)
			for (size_t j = i + 1; j < labels.size(); j++)
			{
				size_t mover = j, fixed = i;
				if (isGlobal[j] != isGlobal[i] && isGlobal[i])
				{
					mover = i;
					fixed = j;
				}
				const Rect a = labelRect(labels[mover]);
				const Rect b = labelRect(labels[fixed]);
				if (!a.intersectsRect(b)) continue;
				Node* m = labels[mover];
				m->setPositionY(m->getPositionY() + ((b.getMaxY() + 2.f) - a.getMinY()));
				moved = true;
			}
		pass++;
	} while (moved && pass < 8);
}

void DeathMarkerLayer::updateVisibility(const Rect& rect)
{
	if (rect.size.width <= 0.f || rect.size.height <= 0.f)
	{
		if (_allMounted) return;
		for (int x = _minSX; x <= _maxSX; x++)
			for (int y = _minSY; y <= _maxSY; y++)
				unmountSection(sectionKey(x, y));
		for (auto& [key, idx] : _sections)
			mountSection(key);
		_minSX = 0;
		_allMounted = true;
		_maxSX = -1;
		_minSY = 0;
		_maxSY = -1;
		return;
	}
	if (_allMounted)
	{
		for (auto& [key, idx] : _sections)
			unmountSection(key);
		_allMounted = false;
		_minSX = 0;
		_maxSX = -1;
		_minSY = 0;
		_maxSY = -1;
	}
	const int minX = std::max((int)(rect.getMinX() / 240.f) - 1, 0);
	const int minY = std::max((int)(rect.getMinY() / 240.f) - 1, 0);
	const int maxX = (int)(rect.getMaxX() / 240.f) + 1;
	const int maxY = (int)(rect.getMaxY() / 240.f) + 1;
	if (_minSX == minX && _maxSX == maxX && _minSY == minY && _maxSY == maxY) return;
	for (int x = _minSX; x <= _maxSX; x++)
		for (int y = _minSY; y <= _maxSY; y++)
			if (maxX < x || x < minX || y < minY || maxY < y) unmountSection(sectionKey(x, y));
	for (int x = minX; x <= maxX; x++)
		for (int y = minY; y <= maxY; y++)
			if (x < _minSX || _maxSX < x || y < _minSY || _maxSY < y) mountSection(sectionKey(x, y));
	_minSX = minX;
	_maxSX = maxX;
	_minSY = minY;
	_maxSY = maxY;
}

bool DeathMarkerLayer::init(const std::vector<int>& cells, Color32 color, bool global, bool animate, const Rect& rect,
							int deathX, int deathY, float durMin, float durMax, float window, int sound, int stride,
							Node* container, bool coloredIcons, bool flipped)
{
	if (!Node::init()) return false;
	_sound = sound;
	_global = global;
	_coloredIcons = coloredIcons;
	_color = color;
	_animate = animate;
	_flipped = flipped;
	_timescale = timescale();
	SpriteFrame* bgFrame = SpriteFrameCache::getInstance()->getSpriteFrameByName("deathMarker_bg_001.png");
	if (!bgFrame) return false;
	// (GD: CCSpriteBatchNode::createWithTexture(the marker sheet, 29) - OpenDash's renderer batches a plain node the same)
	_batch = Node::create();
	addChild(_batch, 0);
	_container = Node::create();
	_container->retain();
	if (container) container->addChild(_container);
	else addChild(_container, 2);

	const bool hasDeath = deathX != INT_MIN;
	stride = std::max(stride, 3);
	const size_t n = cells.size() / (size_t)stride;
	_cells.reserve(n);
	int maxCount = 1;
	for (size_t r = 0; r < n; r++)
	{
		const int* v = cells.data() + r * stride;
		DMCell c;
		c.cx = v[0];
		c.cy = v[1];
		c.pos = Vec2((float)(v[0] * 10) + 5.f, (float)(v[1] * 10) + 5.f);
		c.count = v[2];
		if (stride >= 5)
		{
			c.a = v[3];
			c.b = v[4];
			if (stride >= 6) c.c = v[5];
			if (stride >= 7) c.stars = v[6] < 1 ? 0 : (v[6] > 4 ? 5 : v[6]);
			if (stride >= 8) c.skull = v[7] > 1 ? 2 : (v[7] == 1 ? 1 : 0);
			if (stride >= 9) c.wall = v[8] > 1 ? 2 : (v[8] == 1 ? 1 : 0);
		}
		if (hasDeath)
		{
			const int dx = c.cx - deathX, dy = c.cy - deathY;
			c.priority = (dx == 0 && dy == 0) ? 4 : (dy * dy + dx * dx < 37 ? 1 : 0);
		}
		maxCount = std::max(maxCount, c.count);
		_cells.push_back(c);
	}
	const int count = (int)_cells.size();
	const float frameH = bgFrame->getOriginalSize().height;
	for (DMCell& c : _cells)
	{
		c.scale = ((float)c.count / (float)maxCount) * 0.5f + 0.5f;
		c.labelY = (c.pos.y - 5.f) + c.scale * frameH;
		c.labelX = c.pos.x;
	}
	if (count > 0)
	{
		if (!global)
		{
			// clusters: the busiest cells first claim the unclaimed cells within 2 (radius^2 < 5); the cell's label shows the
			// summed count over the mean x and the highest marker top
			std::unordered_map<uint32_t, int> byCell;
			for (int i = 0; i < count; i++)
				byCell[(uint32_t)_cells[i].cy | ((uint32_t)_cells[i].cx << 16)] = i;
			std::vector<int> order(count);
			for (int i = 0; i < count; i++) order[i] = i;
			std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return _cells[a].count > _cells[b].count; });
			std::vector<bool> claimed(count, false);
			for (int idx : order)
			{
				if (claimed[idx]) continue;
				DMCell& c = _cells[idx];
				float sumX = 0.f, topY = -1e18f;
				int members = 0, total = 0;
				for (int dx = -2; dx <= 2; dx++)
					for (int dy = -2; dy <= 2; dy++)
					{
						if (dx * dx + dy * dy >= 5) continue;
						const int x = c.cx + dx, y = c.cy + dy;
						if (y < 0 || x < 0) continue;
						auto it = byCell.find((uint32_t)y | ((uint32_t)x << 16));
						if (it == byCell.end()) continue;
						const int o = it->second;
						if (claimed[o] && o != idx) continue;
						claimed[o] = true;
						members++;
						total += _cells[o].count;
						sumX += _cells[o].pos.x;
						topY = std::max(topY, _cells[o].labelY);
					}
				c.labelCount = total;
				c.labelX = sumX / (float)members;
				c.labelY = topY;
			}
		}
		// labelled cells rank 2; the one nearest the death (radius^2 < 37) is the selected label (3)
		int best = 37;
		for (int i = 0; i < count; i++)
		{
			DMCell& c = _cells[i];
			if (!labeled(c)) continue;
			c.priority = std::max(c.priority, 2);
			if (hasDeath)
			{
				const int dy = c.cy - deathY, dx = c.cx - deathX;
				const int d = dy * dy + dx * dx;
				if (d < best)
				{
					_selected = i;
					best = d;
				}
			}
		}
	}
	if (_selected >= 0 && _cells[_selected].priority < 3) _cells[_selected].priority = 3;
	// gv 0210: only the selected global badge keeps its numbers
	if (hasDeath && _global && GameManager::getInstance()->getGameVariable("0210"))
		for (int i = 0; i < count; i++)
		{
			if (i == _selected || !labeled(_cells[i])) continue;
			DMCell& c = _cells[i];
			const int dx = c.cx - deathX, dy = c.cy - deathY;
			c.a = c.b = c.stars = c.skull = c.wall = 0;
			c.priority = (dx == 0 && dy == 0) ? 4 : (dy * dy + dx * dx < 37 ? 1 : 0);
		}
	for (int i = 0; i < count; i++)
		_sections[sectionKey((int)(_cells[i].pos.x / 240.f), (int)(_cells[i].pos.y / 240.f))].push_back(i);
	updateVisibility(rect);

	if (!animate)
	{
		if (_sound != 0 && !_cells.empty()) playMarkerSound();
		return true;
	}

	// the reveal: the cells on screen (or all of them), shuffled, then ordered: the death / selected cells, the labelled
	// ones (nearest the death first) spread among the rest every `every` markers
	std::vector<int> pool;
	if (!_allMounted)
	{
		const Rect area(rect.origin.x - 40.f, rect.origin.y - 40.f, rect.size.width + 80.f, rect.size.height + 80.f);
		for (int x = _minSX; x <= _maxSX; x++)
			for (int y = _minSY; y <= _maxSY; y++)
			{
				auto it = _sections.find(sectionKey(x, y));
				if (it == _sections.end()) continue;
				for (int idx : it->second)
					if (area.containsPoint(_cells[idx].pos)) pool.push_back(idx);
			}
	}
	else
		for (int i = 0; i < count; i++) pool.push_back(i);
	for (int i = (int)pool.size() - 1; i > 0; i--)
	{
		int j = (int)((float)GameToolbox::randomInt(0, 0x7fffffff) * 4.656613e-10f * (float)(i + 1));
		if (i < j) j = i;
		std::swap(pool[i], pool[j]);
	}
	std::vector<int> first, labelled, rest;
	for (int idx : pool)
	{
		const int p = _cells[idx].priority;
		if (p >= 3) first.push_back(idx);
		else if (p == 2) labelled.push_back(idx);
		else rest.push_back(idx);
	}
	auto byPriority = [&](int a, int b) { return _cells[a].priority > _cells[b].priority; };
	std::stable_sort(first.begin(), first.end(), byPriority);
	std::stable_sort(rest.begin(), rest.end(), byPriority);
	if (hasDeath)
		std::stable_sort(labelled.begin(), labelled.end(), [&](int a, int b) {
			const int ay = _cells[a].cy - deathY, ax_ = _cells[a].cx - deathX;
			const int by = _cells[b].cy - deathY, bx = _cells[b].cx - deathX;
			return ay * ay + ax_ * ax_ < by * by + bx * bx;
		});

	const int total = (int)(first.size() + labelled.size() + rest.size());
	const float ts = _timescale;
	float step = ts * 0.1f;
	float avail = 0.f;
	int every = 1;
	bool everyFromStep = true;
	if (total < 1 || window <= 0.f)
		avail = 0.f;
	else
	{
		_duration = durMin + std::min((float)total / 40.f, 1.f) * (durMax - durMin);
		float extra = 0.f;
		if (_global && _selected >= 0 && !GameManager::getInstance()->getGameVariable("0208"))
		{
			extra = ts * 0.5f;
			const DMCell& s = _cells[_selected];
			if (s.stars > 0 || s.skull > 1 || s.wall > 1) extra += 0.2f * ts;
		}
		avail = (((window + _duration + extra) - 0.3f * ts) - 0.4f) - step;
		if (total == 1)
			step = std::min(step, 0.f);
		else
		{
			const float per = avail / (float)(total - 1);
			if (per >= 0.f) step = std::min(step, per);
			else if (step >= 0.f)
			{
				step = 0.f;
				everyFromStep = false;
			}
		}
	}
	if (everyFromStep && step > 0.f) every = std::max(1, (int)((ts * 0.25f) / step + 0.5f));

	std::vector<int> order(first);
	size_t lastLabelled = 0;
	{
		size_t li = 0, ri = 0;
		const size_t merged = labelled.size() + rest.size();
		for (size_t k = 1; k <= merged; k++)
		{
			if (li < labelled.size() && (ri >= rest.size() || (li + 1) * (size_t)every <= k))
			{
				order.push_back(labelled[li++]);
				lastLabelled = order.size() - 1;
			}
			else
				order.push_back(rest[ri++]);
		}
	}
	float slow = step;
	const int last = (int)lastLabelled;
	if (avail > 0.f && last < total - 1)
	{
		slow = (avail - step * (float)lastLabelled) / (float)((total - 1) - last);
		slow = std::max(slow, step);
		slow = std::min(slow, _timescale * 0.2f);
	}
	for (int i = 0; i < total; i++)
	{
		DMCell& c = _cells[order[i]];
		if (!c.marker) continue;
		const float d = (_global ? step * 0.5f : 0.f) + (last < i ? (float)(i - last) * slow + step * (float)lastLabelled : (float)i * step);
		c.marker->setScale(0.f);
		auto* pop = EaseElasticOut::create(ScaleTo::create(0.4f, c.scale), 0.5f);
		if (_sound == 0) c.marker->runAction(Sequence::create(DelayTime::create(d), pop, nullptr));
		else
			c.marker->runAction(Sequence::create(DelayTime::create(d), CallFunc::create([this]() { playMarkerSound(); }), pop, nullptr));
		if (c.label)
		{
			c.label->setScale(0.f);
			c.label->runAction(Sequence::create(DelayTime::create(d),
												EaseElasticOut::create(ScaleTo::create(0.4f, _flipped ? -0.5f : 0.5f, 0.5f), 0.5f), nullptr));
		}
	}
	// the selected label flashes twice once the reveal reaches it; the local one then counts its new death in
	if (_selected >= 0 && _cells[_selected].label)
	{
		Color32 flash, base;
		if (!_global)
		{
			flash = GameToolbox::transformColor(_color, 0.f, -0.5f, 0.5f, true, true);
			base = _color;
		}
		else
		{
			flash = Color32(255, 50, 0);
			base = Color32(185, 0, 0);
		}
		if (Node* back = _cells[_selected].label->getChildByTag(kBgTag))
			back->runAction(Sequence::create(DelayTime::create(_timescale * 0.3f), TintTo::create(0.08f, flash.r, flash.g, flash.b),
											 TintTo::create(0.22f, base.r, base.g, base.b), TintTo::create(0.08f, flash.r, flash.g, flash.b),
											 TintTo::create(0.22f, base.r, base.g, base.b), nullptr));
		if (!_global)
			runAction(Sequence::create(DelayTime::create(_timescale * 0.3f), CallFunc::create([this]() { tickDeathCountLabel(); }), nullptr));
	}
	return true;
}
