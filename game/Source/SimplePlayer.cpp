#include <fmt/format.h>
#include "GameToolbox/enums.h"
#include "SimplePlayer.h"

#include "axmol/2d/SpriteFrameCache.h"

#include "GameManager.h"
#include "GameToolbox/conv.h"

USING_NS_AX;

namespace
{
// ccColor3B semantics on axmol's Color32 (whose setColor also writes the alpha): keep the node's opacity.
void setRGB(Node* n, const Color32& c)
{
	if (!n) return;
	n->setColor(Color32(c.r, c.g, c.b, n->getOpacity()));
}

bool isBlack(const Color32& c) { return c.r == 0 && c.g == 0 && c.b == 0; }

// GameToolbox::strongColor (gd-ida-decomp.cpp:43436): a colour with no 255 channel is scaled up so its
// largest channel reaches 255, by at most x1.5 (truncated per channel).
Color32 strongColor(const Color32& c)
{
	if (c.r == 255 || c.g == 255 || c.b == 255) return Color32(c.r, c.g, c.b);
	int mx = c.b;
	if (mx < c.g) mx = c.g;
	if (mx < c.r) mx = c.r;
	float k = 255.f / (float)mx;   // mx == 0 -> inf -> clamped to 1.5 (black stays black)
	if (k > 1.5f) k = 1.5f;
	return Color32((uint8_t)(unsigned)((float)c.r * k), (uint8_t)(unsigned)((float)c.g * k),
				   (uint8_t)(unsigned)((float)c.b * k));
}

Sprite* makePart(const std::string& frame)
{
	auto spr = Sprite::createWithSpriteFrameName(frame);
	if (!spr) spr = Sprite::create();   // a frameless placeholder (zero rect), replaced by setFrames
	spr->setStretchEnabled(false);
	return spr;
}

void setFrame(Sprite* s, const char* name)
{
	if (!s || !name) return;
	if (auto f = SpriteFrameCache::getInstance()->findFrame(name)) s->setSpriteFrame(f);
}
} // namespace

SimplePlayer* SimplePlayer::create(int id)
{
	auto pRet = new (std::nothrow) SimplePlayer();
	if (pRet && pRet->init(id))
	{
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

// SimplePlayer::init (:333583-333717)
bool SimplePlayer::init(int id)
{
	if (id <= 0) id = 1;
	else if (id >= GameManager::countForType(0)) id = GameManager::countForType(0);
	if (!Sprite::init()) return false;
	setTextureRect(Rect(0.f, 0.f, 0.f, 0.f));   // vtable+560 with CCRectZero: no quad, contentSize 0

	GameManager::getInstance()->loadIcon(id, 0);
	const std::string base = fmt::format("player_{:02d}", id);

	m_firstLayer = makePart(base + "_001.png");
	addChild(m_firstLayer, 1);
	const Vec2 centre = m_firstLayer->getContentSize() * 0.5f;

	m_secondLayer = makePart(base + "_2_001.png");
	m_firstLayer->addChild(m_secondLayer, -1);
	m_secondLayer->setPosition(centre);

	m_birdDome = makePart(base + "_2_001.png");   // placeholder frame, shown only for the UFO
	m_firstLayer->addChild(m_birdDome, -2);
	m_birdDome->setPosition(centre);

	m_outlineSprite = makePart(base + "_glow_001.png");
	m_firstLayer->addChild(m_outlineSprite, -3);
	m_outlineSprite->setPosition(centre);
	m_outlineSprite->setVisible(false);

	m_detailSprite = makePart(base + "_2_001.png");   // placeholder frame, shown only if _extra_001 exists
	m_firstLayer->addChild(m_detailSprite, 1);
	m_detailSprite->setPosition(centre);

	updatePlayerFrame(id, kIconTypeCube);
	return true;
}

// createRobotSprite (:331554): at z 0, hidden; a new id rebuilds it (GJRobotSprite has no in-place updateFrame)
void SimplePlayer::createRobotSprite(int id)
{
	if (m_robotSprite && _robotID == id) return;
	if (m_robotSprite) m_robotSprite->removeFromParent();
	m_robotSprite = GJRobotSprite::create(GJRobotSprite::Kind::Robot, id);
	_robotID = id;
	if (!m_robotSprite) return;
	m_robotSprite->runAnimation("idle");
	addChild(m_robotSprite, 0);
	m_robotSprite->setVisible(false);
}

// createSpiderSprite (:331586): same, at (0, -1.5)
void SimplePlayer::createSpiderSprite(int id)
{
	if (m_spiderSprite && _spiderID == id) return;
	if (m_spiderSprite) m_spiderSprite->removeFromParent();
	m_spiderSprite = GJRobotSprite::create(GJRobotSprite::Kind::Spider, id);
	_spiderID = id;
	if (!m_spiderSprite) return;
	m_spiderSprite->runAnimation("idle");
	addChild(m_spiderSprite, 0);
	m_spiderSprite->setVisible(false);
	m_spiderSprite->setPosition(Vec2(0.f, -1.5f));
}

// SimplePlayer::updatePlayerFrame (:332254-332342; PC 0x27a090 for the 2.2081 maxima)
void SimplePlayer::updatePlayerFrame(int id, IconType type)
{
	const char* name = GameToolbox::getNameGamemode(type);   // "player" for unknown types
	int max = GameManager::countForType((int)type);
	if (max <= 0)
	{
		type = kIconTypeCube;
		max = GameManager::countForType(0);
	}

	if (m_robotSprite) m_robotSprite->setVisible(type == kIconTypeRobot);
	if (m_spiderSprite) m_spiderSprite->setVisible(type == kIconTypeSpider);
	const bool flat = type != kIconTypeRobot && type != kIconTypeSpider;
	m_firstLayer->setVisible(flat);
	m_secondLayer->setVisible(flat);
	m_birdDome->setVisible(flat);

	if (id <= 0) id = 1;
	else if (id > max) id = max;

	GameManager::getInstance()->loadIcon(id, (int)type);

	if (type == kIconTypeRobot || type == kIconTypeSpider)
	{
		if (type == kIconTypeRobot) createRobotSprite(id);
		else createSpiderSprite(id);
		if (GJRobotSprite* rs = type == kIconTypeRobot ? m_robotSprite : m_spiderSprite)
			rs->setVisible(true);
		updateColors();   // a rebuilt GJRobotSprite takes the current colours (GD's updateFrame keeps them)
		return;
	}

	const std::string first = fmt::format("{}_{:02d}_001.png", name, id);
	const std::string second = fmt::format("{}_{:02d}_2_001.png", name, id);
	const std::string dome = fmt::format("{}_{:02d}_3_001.png", name, id);
	const std::string glow = fmt::format("{}_{:02d}_glow_001.png", name, id);
	const std::string extra = fmt::format("{}_{:02d}_extra_001.png", name, id);
	setFrames(first.c_str(), second.c_str(), type == kIconTypeUfo ? dome.c_str() : nullptr, glow.c_str(), extra.c_str());

	m_firstLayer->setScale(1.f);
	if (type == kIconTypeBall)
	{
		m_firstLayer->setScale(0.9f);
		m_firstLayer->setPosition(Vec2(0.f, 0.f));
	}
	else
		m_firstLayer->setPosition(Vec2(0.f, type == kIconTypeUfo ? -7.f : 0.f));
}

// SimplePlayer::setFrames (:332130-332252). Glow visibility is left to updateColors.
void SimplePlayer::setFrames(const char* firstFrame, const char* secondFrame, const char* domeFrame, const char* glowFrame,
							 const char* extraFrame)
{
	setFrame(m_firstLayer, firstFrame);
	setFrame(m_secondLayer, secondFrame);
	setFrame(m_outlineSprite, glowFrame);
	const Vec2 centre = m_firstLayer->getContentSize() * 0.5f;
	m_secondLayer->setPosition(centre);
	m_outlineSprite->setPosition(m_secondLayer->getPosition());
	if (domeFrame)
	{
		setFrame(m_birdDome, domeFrame);
		m_birdDome->setPosition(m_secondLayer->getPosition());
		m_birdDome->setVisible(true);
	}
	else
		m_birdDome->setVisible(false);

	SpriteFrame* ef = extraFrame ? SpriteFrameCache::getInstance()->findFrame(extraFrame) : nullptr;
	if (ef)
	{
		m_detailSprite->setSpriteFrame(ef);
		m_detailSprite->setPosition(m_secondLayer->getPosition());
		m_detailSprite->setVisible(true);
	}
	else
		m_detailSprite->setVisible(false);
}

// SimplePlayer::setColors (:331891)
void SimplePlayer::setColors(Color32 color1, Color32 color2)
{
	setRGB(m_firstLayer, color1);
	setRGB(m_secondLayer, color2);
	updateColors();
}

// SimplePlayer::setColor (:332031)
void SimplePlayer::setColor(const Color32& color)
{
	setRGB(m_firstLayer, color);
	updateColors();
}

// SimplePlayer::setSecondColor (:332070)
void SimplePlayer::setSecondColor(Color32 color)
{
	setRGB(m_secondLayer, color);
	updateColors();
}

// SimplePlayer::updateColors (:331709): glow = the first non-black of secondary / primary / white, strongColor'd unless
// a custom glow colour is set; the outline shows when the primary is black or m_hasGlowOutline.
void SimplePlayer::updateColors()
{
	if (!m_firstLayer || !m_secondLayer) return;
	const Color32 c1 = m_firstLayer->getColor();
	const Color32 c2 = m_secondLayer->getColor();
	const bool c1Black = isBlack(c1);
	Color32 glow = !isBlack(c2) ? c2 : !c1Black ? c1 : Color32(255, 255, 255);
	glow = strongColor(glow);
	if (m_hasCustomGlowColor) glow = m_glowColor;
	setRGB(m_outlineSprite, glow);
	m_outlineSprite->setVisible(c1Black || m_hasGlowOutline);
	for (GJRobotSprite* rs : {m_robotSprite, m_spiderSprite})
	{
		if (!rs) continue;
		rs->setColors(Color32(c1.r, c1.g, c1.b), Color32(c2.r, c2.g, c2.b));   // updateColor01 / updateColor02
		rs->setGlowColor(Color32(glow.r, glow.g, glow.b));                     // updateGlowColor(glow, true)
		if (c1Black || m_hasGlowOutline) rs->showGlow();
		else rs->hideGlow();
	}
}

// SimplePlayer::enableCustomGlowColor / disableCustomGlowColor (:331667 / :331689): no updateColors
void SimplePlayer::enableCustomGlowColor(Color32 color)
{
	m_hasCustomGlowColor = true;
	m_glowColor = Color32(color.r, color.g, color.b);
}

void SimplePlayer::disableCustomGlowColor() { m_hasCustomGlowColor = false; }

void SimplePlayer::tryEnableCustomGlowColor(int colorIdx)
{
	if (colorIdx >= 0) enableCustomGlowColor(GameToolbox::colorForIdx(colorIdx));
	else disableCustomGlowColor();
}

void SimplePlayer::setGlowOutline(Color32 color)
{
	enableCustomGlowColor(color);
	m_hasGlowOutline = true;
	updateColors();
}

void SimplePlayer::disableGlowOutline()
{
	disableCustomGlowColor();
	m_hasGlowOutline = false;
	updateColors();
}

// SimplePlayer::setOpacity (:330113): every part (and the robot / spider) gets it
void SimplePlayer::setOpacity(uint8_t opacity)
{
	for (Sprite* s : {m_firstLayer, m_secondLayer, m_birdDome, m_outlineSprite, m_detailSprite})
		if (s) s->setOpacity(opacity);
	if (m_robotSprite) m_robotSprite->setOpacity(opacity);
	if (m_spiderSprite) m_spiderSprite->setOpacity(opacity);
}

// SimplePlayer::hideSecondary (:332090)
void SimplePlayer::hideSecondary()
{
	m_secondLayer->setVisible(false);
	m_birdDome->setVisible(false);
	m_detailSprite->setVisible(false);
	m_outlineSprite->setVisible(false);
	for (GJRobotSprite* rs : {m_robotSprite, m_spiderSprite})
	{
		if (!rs) continue;
		rs->hideSecondary();
		rs->hideGlow();
	}
}

// SimplePlayer::hideAll (GD's inline body, bindings)
void SimplePlayer::hideAll()
{
	m_firstLayer->setVisible(false);
	m_secondLayer->setVisible(false);
	if (m_birdDome) m_birdDome->setVisible(false);
	if (m_outlineSprite) m_outlineSprite->setVisible(false);
	if (m_detailSprite) m_detailSprite->setVisible(false);
	if (m_robotSprite) m_robotSprite->setVisible(false);
	if (m_spiderSprite) m_spiderSprite->setVisible(false);
}
