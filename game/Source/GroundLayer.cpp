#include "GroundLayer.h"

#include <algorithm>
#include <cmath>

#include "PlayLayer.h"
#include "axmol/base/Director.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/conv.h"
#include "fmt/format.h"

USING_NS_AX;

GroundLayer* GroundLayer::create(int groundID, int lineType)
{
	auto* layer = new (std::nothrow) GroundLayer();
	if (!layer || !layer->init(groundID, lineType))
	{
		delete layer;
		return nullptr;
	}
	layer->autorelease();
	return layer;
}

// GJGroundLayer::init (0x386d80): no content size (it scales about the surface), the ground id clamped to 1..22, the
// line, the two shadows, then the ground row in its batch node (z 2), and for ids 8+ the grass row (z 3); tiles start
// coloured (0, 102, 255)
bool GroundLayer::init(int groundID, int lineType)
{
	if (!Layer::init()) return false;
	setContentSize(Size(0.f, 0.f));
	const auto* director = Director::getInstance();
	const Size winSize = director->getVisibleSize();
	const Vec2 winOrigin = director->getVisibleOrigin();

	const int id = std::max(1, std::min(groundID, 22));
	_tileName = GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_001.png", id));
	_sprite = Sprite::create(_tileName);
	if (!_sprite)   // (a missing sheet falls back to ground 1)
	{
		_tileName = GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_001.png", 1));
		_sprite = Sprite::create(_tileName);
	}
	if (!_sprite) return false;

	_lineAdditive = true;
	createLine(lineType);

	// groundSquareShadow_001 x2: anchor (0, 1) at (screen left - 1, 0), tag 0; anchor (1, 1) at (screen right + 1, 0),
	// flipped, tag 1; both z 6, opacity 100, scaleX 0.7, blend (DST_COLOR, ONE_MINUS_SRC_ALPHA)
	const BlendFunc shadowBlend{rhi::BlendFactor::DST_COLOR, rhi::BlendFactor::ONE_MINUS_SRC_ALPHA};
	Sprite* shadows[2] = {Sprite::createWithSpriteFrameName("groundSquareShadow_001.png"),
						  Sprite::createWithSpriteFrameName("groundSquareShadow_001.png")};
	for (int side = 0; side < 2; ++side)
	{
		Sprite* s = shadows[side];
		s->setStretchEnabled(false);
		s->setAnchorPoint(Vec2(side ? 1.f : 0.f, 1.f));
		s->setPosition(Vec2(side ? winOrigin.x + winSize.width + 1.f : winOrigin.x - 1.f, 0.f));
		addChild(s, 6);
		s->setTag(side);
		if (side) s->setFlippedX(true);
		s->setOpacity(100);
		s->setScaleX(0.7f);
		s->setBlendFunc(shadowBlend);
	}
	_shadowRight = shadows[1];

	// the ground row: one tile per texture width over the screen, plus one (GD), plus one more as the margin the mirror
	// flip's -w offset needs
	_bodyNode = Node::create();
	addChild(_bodyNode, 2);
	_sprite->setStretchEnabled(false);
	_textureWidth = _sprite->getTextureRect().size.width;
	_groundWidth = winSize.width + 10.f;
	const int count = static_cast<int>(std::ceil(winSize.width / _textureWidth)) + 2;
	_sprite->setAnchorPoint(Vec2(0.f, 1.f));
	_sprite->setPosition(Vec2(0.f, _sprite->getContentSize().height - 128.f));
	_bodyNode->addChild(_sprite);
	m_groundTiles.push_back(_sprite);
	loadGroundSprites(count, true);
	if (groundID >= 8)
	{
		_grassName = GameToolbox::getTextureString(fmt::format("groundSquare_{:02}_2_001.png", id));
		_grassNode = Node::create();
		addChild(_grassNode, 3);
		loadGroundSprites(count, false);
	}
	updateGroundColors(Color32(0, 102, 255, 255), Color32(0, 102, 255, 255));
	return true;
}

// GJGroundLayer::loadGroundSprites (0x387320): the row grows or shrinks to `count` tiles; a new tile sits at
// (i * texture width, texture height - 128) anchored (0, 1) on the ground row, at (i * width, 0) on the grass row
void GroundLayer::loadGroundSprites(int count, bool ground1)
{
	std::vector<Sprite*>& row = ground1 ? m_groundTiles : m_grassTiles;
	Node* batch = ground1 ? _bodyNode : _grassNode;
	const std::string& file = ground1 ? _tileName : _grassName;
	if (!batch || file.empty()) return;
	while ((int)row.size() > count && row.size() > 1)
	{
		row.back()->removeFromParent();
		row.pop_back();
	}
	while ((int)row.size() < count)
	{
		Sprite* s = Sprite::create(file);
		if (!s)
		{
			if (!ground1) _grassName.clear();   // (this ground has no grass sheet)
			break;
		}
		s->setStretchEnabled(false);
		batch->addChild(s);
		const float y = ground1 ? s->getContentSize().height - 128.f : 0.f;
		s->setPosition(Vec2(static_cast<float>(row.size()) * _textureWidth, y));
		s->setAnchorPoint(Vec2(0.f, 1.f));
		// (GD makes it white until the level colours are next applied; the row's colour is taken at once)
		if (!row.empty()) s->setColor(row.front()->getColor());
		row.push_back(s);
	}
}

// GJGroundLayer::createLine (0x3875e0): floorLine_01 for type 1, floorLine_02 for 2 / 3, at (W / 2, 0.5 | 0.2), anchor
// (0.5, 1), z 5, tag 2, additive (770, 1); types 2 / 3 stretched to W + 10, type 3 twice as tall
void GroundLayer::createLine(int lineType)
{
	if (_line)
	{
		_line->removeFromParent();
		_line = nullptr;
	}
	_lineType = std::clamp(lineType, 1, 3);
	const auto* director = Director::getInstance();
	const Size winSize = director->getVisibleSize();
	_line = Sprite::createWithSpriteFrameName(fmt::format("floorLine_{:02}_001.png", _lineType != 1 ? 2 : 1));
	if (!_line) _line = Sprite::createWithSpriteFrameName("floorLine_001.png");
	_line->setStretchEnabled(false);
	addChild(_line, 5);
	_line->setPosition(Vec2(director->getVisibleOrigin().x + winSize.width * 0.5f, _lineType == 1 ? 0.5f : 0.2f));
	_line->setAnchorPoint(Vec2(0.5f, 1.f));
	_line->setTag(2);
	_lineNormalBlend = _line->getBlendFunc();
	if (_lineAdditive) _line->setBlendFunc(GameToolbox::getBlending());
	if (_lineType > 1) _line->setScaleX((winSize.width + 10.f) / _line->getTextureRect().size.width);
	if (_lineType == 3) _line->setScaleY(2.f);
}

// scaleGround (0x3877c0), while the layer has a parent: width = winW / scaleX + 10 and the rows re-sized to
// ceil(width / w) + 1 tiles (+1, the flip margin of init); the line takes 1 / scaleX (type 1) or (winW + 10) / scaleX
// over its width, centred at width / 2 - 5; then updateShadows
float GroundLayer::scaleGround(float s)
{
	setScaleX(s);
	setScaleY(getScaleY() < 0.f ? -s : s);
	const float before = _groundWidth;
	if (getParent())
	{
		const float W = Director::getInstance()->getVisibleSize().width;
		const float sx = std::max(std::fabs(getScaleX()), 0.05f);   // (a zoom of 0 mid-transition must not ask for infinite tiles)
		_groundWidth = W / sx + 10.f;
		const int count = std::min(static_cast<int>(std::ceil(_groundWidth / _textureWidth)) + 2, 256);
		loadGroundSprites(count, true);
		loadGroundSprites(count, false);
		if (_line)
		{
			_line->setScaleX(_lineType <= 1 ? 1.f / sx : ((W + 10.f) / sx) / _line->getTextureRect().size.width);
			_line->setPosition(Vec2(_groundWidth * 0.5f - 5.f, _line->getPositionY()));
		}
	}
	updateShadows();
	return _groundWidth - before;
}

// GJGroundLayer::updateShadows (0x387a00): the right shadow (tag 1) at (winW / scaleX + 1, 0)
void GroundLayer::updateShadows()
{
	const float sx = std::max(std::fabs(getScaleX()), 0.05f);
	if (_shadowRight) _shadowRight->setPosition(Vec2(Director::getInstance()->getVisibleSize().width / sx + 1.f, 0.f));
}

// GJGroundLayer::updateGround01Color / updateGround02Color: every body / grass tile. setColor(Color32) resets the opacity,
// so it is restored to 255 after.
void GroundLayer::updateGroundColors(Color32 body, Color32 grass)
{
	body.a = 255;
	grass.a = 255;
	// (a tile already showing it is left alone: setColor re-cascades + re-notifies every tile every frame)
	for (Sprite* tile : m_groundTiles)
		if (!(tile->getColor() == body) || tile->getOpacity() != 255) { tile->setColor(body); tile->setOpacity(255); }
	for (Sprite* g : m_grassTiles)
		if (!(g->getColor() == grass) || g->getOpacity() != 255) { g->setColor(grass); g->setOpacity(255); }
}

// GJBaseGameLayer::updateLevelColors (:418734-418759) for the line: colour, THEN opacity (the colour
// setter would clobber it), then GJGroundLayer::updateLineBlend (:382377): additive 770/1 vs normal.
void GroundLayer::updateLine(Color32 color, uint8_t opacity, bool additive)
{
	if (!_line) return;
	_line->setColor(color);
	_line->setOpacity(opacity);
	if (_lineAdditive != additive)
	{
		_lineAdditive = additive;
		_line->setBlendFunc(additive ? GameToolbox::getBlending() : _lineNormalBlend);
	}
}

// updateGroundPos (:382558): the batch nodes' x; the layer itself stays put.
void GroundLayer::setGroundX(float x)
{
	if (_bodyNode) _bodyNode->setPositionX(x);
	if (_grassNode) _grassNode->setPositionX(x);
}

// updateCameraBGArt (:431183-431199): x = nodeX + dx, wrapped into (-w, 0]; while the mirror flip is
// running (+708 != 0) a further -w. dx is already -camDelta * (1 - 2 * flip).
float GroundLayer::scrollGround(float dx, float flipValue)
{
	const float w = _textureWidth;
	float x = (_bodyNode ? _bodyNode->getPositionX() : 0.f) + dx;
	while (x < -w) x += w;
	while (x > 0.f) x -= w;
	if (flipValue != 0.f) x -= w;
	setGroundX(x);
	return x;
}

// the ground channels 1001 (body) and 1009 (grass, else the body's), shown through an active colour flash
// (GJBaseGameLayer::visitWithColorFlash :433457: black stays black); the default blue without a level
void GroundLayer::update(float)
{
	Color32 body(0, 102, 255, 255);
	Color32 grass = body;
	if (auto* level = BaseGameLayer::getInstance())
	{
		if (auto it = level->_colorChannels.find(1001); it != level->_colorChannels.end()) body = it->second.shown();
		grass = body;
		if (auto it = level->_colorChannels.find(1009); it != level->_colorChannels.end()) grass = it->second.shown();
	}
	PlayLayer* flashLayer = PlayLayer::getInstance();
	if (flashLayer && flashLayer->colorFlashVisible())
	{
		auto flash = [](Color32 c) { return (c.r || c.g || c.b) ? PlayLayer::colorFlashTransform(c) : c; };
		body = flash(body);
		grass = flash(grass);
	}
	updateGroundColors(body, grass);
}
