#include "CurrencyRewardLayer.h"

#include <algorithm>
#include <cmath>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/base/Director.h"
#include <fmt/format.h>

#include "CircleWave.h"
#include "GameStatsManager.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/rand.h"

USING_NS_AX;

namespace
{
	// GD's rand() * 4.6566e-10 (rand() / 2^31 on Android): a uniform [0, 1)
	float rnd01() { return (float)GameToolbox::randomInt(0, 0x7fffffff) * 4.6566e-10f; }

	ax::Color colorF(int r, int g, int b, float a = 1.f) { return ax::Color(r / 255.f, g / 255.f, b / 255.f, a); }

	// a CCSpriteBatchNode with glBlendFunc(GL_SRC_ALPHA, GL_ONE) draws every descendant additively
	void setAdditiveRecursive(Node* n)
	{
		if (auto s = dynamic_cast<Sprite*>(n))
			s->setBlendFunc(BlendFunc::ADDITIVE);
		for (auto c : n->getChildren())
			setAdditiveRecursive(c);
	}
}

// ---- CurrencySprite ----------------------------------------------------------------------------------

CurrencySprite* CurrencySprite::create(int type, bool noGlow)
{
	auto ret = new (std::nothrow) CurrencySprite();
	if (ret && ret->init(type, noGlow))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

CurrencySprite::~CurrencySprite()
{
	AX_SAFE_RELEASE(_glow);
}

void CurrencySprite::setPositionWithFollower(const Vec2& p)
{
	setPosition(p);
	if (_follower)
		_follower->setPosition(p);
}

void CurrencySprite::setRotationWithFollower(float r)
{
	setRotation(r);
	if (_follower)
		_follower->setRotation(r);
}

// CurrencySprite::init (:538282-538585; PC 0xa33e0). Glow base scale (float arg of the first setScale, missing from the Android dump)
// is from PC 2.2081: 0.63 for a diamond, else 0.6 (0xa47d3-0xa47eb), times 1.5 for the key.
bool CurrencySprite::init(int type, bool noGlow)
{
	std::string frame, glowFrame;
	Color32 c1{255, 255, 255}, c2{255, 255, 255}, c3{255, 255, 255};
	float glowMult = 1.f;
	switch (type)
	{
	case 2:
		frame = "GJ_bigStar_noShadow_001.png";
		glowFrame = "GJ_bigStar_glow_001.png";
		c1 = {255, 150, 0};
		c2 = {255, 150, 0};
		c3 = {255, 200, 0};
		break;
	case 3:
		frame = "GJ_bigDiamond_noShadow_001.png";
		glowFrame = "GJ_bigDiamond_glow_001.png";
		c1 = {(uint8_t)(rnd01() * 125.f + 130.f), 255, 255};
		c2 = {(uint8_t)(rnd01() * 125.f + 130.f), 255, 255};
		c3 = {(uint8_t)(rnd01() * 175.f + 80.f), 255, 255};
		break;
	case 9:
		frame = "GJ_bigKey_001.png";
		glowFrame = "GJ_bigKey_glow_001.png";
		glowMult = 1.5f;
		break;
	case 15:
		frame = "GJ_bigMoon_noShadow_001.png";
		glowFrame = "GJ_bigMoon_glow_001.png";
		c1 = {0, 150, 255};
		c2 = {0, 150, 255};
		c3 = {0, 200, 255};
		break;
	case 4: case 5: case 6: case 7: case 8: case 10: case 11: case 12: case 13: case 14:
		return false;   // shards: not ported
	default:
		frame = "currencyOrb_001.png";
		break;
	}
	if (!Sprite::initWithSpriteFrameName(frame))
		return false;
	if (!glowFrame.empty() && !noGlow)
	{
		_glow = Sprite::createWithSpriteFrameName(glowFrame);
		if (_glow)
		{
			_glow->setScale(type == 3 ? 0.63f : 0.6f);
			_glow->setScale(_glow->getScale() * glowMult);
			_glow->retain();
			_glow->setColor(c1);
			const float dir = rnd01() > 0.5f ? 1.f : -1.f;
			if (auto burst1 = Sprite::createWithSpriteFrameName("shineBurst_001.png"))
			{
				_glow->addChild(burst1);
				burst1->setPosition(_glow->getContentSize() * 0.5f);
				burst1->runAction(RepeatForever::create(RotateBy::create(1.f, (rnd01() * 0.5f + 0.5f) * 180.f * dir)));
				burst1->setScale(rnd01() + 1.8f);
				burst1->setColor(c2);   // setColor(Color32) sets the opacity too: the opacity goes after it
				burst1->setOpacity((uint8_t)((rnd01() * 0.4f + 0.6f) * 255.f));
				if (auto burst2 = Sprite::createWithSpriteFrameName("shineBurst_001.png"))
				{
					burst1->addChild(burst2);
					burst2->setPosition(burst1->getContentSize() * 0.5f);
					burst2->setScale(0.8f);
					burst2->setColor(c3);
					burst2->runAction(RepeatForever::create(RotateBy::create(1.f, -(dir * ((rnd01() * 0.5f + 0.5f) * 180.f)))));
				}
			}
			if (auto flash = Sprite::createWithSpriteFrameName(glowFrame))
			{
				addChild(flash, 10);
				flash->setPosition(getContentSize() * 0.5f);
				flash->runAction(EaseIn::create(FadeOut::create(0.5f), 1.3f));
			}
		}
	}
	_type = type;
	return true;
}

// ---- CurrencyRewardLayer -----------------------------------------------------------------------------

CurrencyRewardLayer* CurrencyRewardLayer::create(int orbs, int stars, int moons, int diamonds, int special1Type,
												 int special1Count, int special2Type, int special2Count, Vec2 start,
												 int rewardType, float yOffset, float time)
{
	auto ret = new (std::nothrow) CurrencyRewardLayer();
	if (ret && ret->init(orbs, stars, moons, diamonds, special1Type, special1Count, special2Type, special2Count, start,
						 rewardType, yOffset, time))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

CurrencyRewardLayer* CurrencyRewardLayer::create(int orbs, int stars, int diamonds)
{
	const auto win = Director::getInstance()->getVisibleSize();
	return create(orbs, stars, 0, diamonds, 0, 0, 0, 0, Vec2(win.width * 0.5f, win.height * 0.5f), 0, 0.f, 1.f);
}

CurrencyRewardLayer::~CurrencyRewardLayer()
{
	for (auto s : _objects)
		if (s->_particle)
		{
			s->_particle->release();
			s->_particle = nullptr;
		}
}

// CurrencySprite::spriteTypeToStat (:537694)
std::string CurrencyRewardLayer::spriteTypeToStat(int type)
{
	switch (type)
	{
	case 4: return "18";
	case 5: return "19";
	case 6: return "17";
	case 7: return "16";
	case 8: return "20";
	case 9: return "21";
	case 10: return "23";
	case 11: return "24";
	case 12: return "25";
	case 13: return "26";
	case 14: return "27";
	default: return "";
	}
}

// CurrencyRewardLayer::init (:539264-540218)
bool CurrencyRewardLayer::init(int orbs, int stars, int moons, int diamonds, int special1Type, int special1Count,
							   int special2Type, int special2Count, Vec2 start, int rewardType, float yOffset, float time)
{
	if (!ax::Node::init())
		return false;
	_time = time;
	_rewardType = rewardType;
	if (special1Type && special1Type == special2Type)
	{
		special1Count += special2Count;
		special2Count = 0;
		special2Type = 0;
	}
	const auto win = Director::getInstance()->getVisibleSize();
	const std::string bigFont = GameToolbox::getTextureString("bigFont.fnt");

	// two GJ_GameSheet03 batches: +376 additive (orbs + glow bursts) z 1, +372 normal z 2
	_additiveBatch = Node::create();
	addChild(_additiveBatch, 1);
	_normalBatch = Node::create();
	addChild(_normalBatch, 2);
	_counterNode = Node::create();
	_counterNode->setContentSize(Size(0.f, 0.f));
	addChild(_counterNode, 4);
	const Vec2 counterPos(win.width - 40.f, win.height - 5.f + yOffset);
	_counterNode->setPosition(counterPos);

	_orbs = GameStatsManager::getStat("14") - orbs;
	_stars = GameStatsManager::getStat("6") - stars;
	_moons = GameStatsManager::getStat("28") - moons;
	_diamonds = GameStatsManager::getStat("13") - diamonds;
	const std::string s1 = spriteTypeToStat(special1Type);
	if (!s1.empty())
		_special1 = GameStatsManager::getStat(s1) - special1Count;
	else
		special1Type = 0;
	const std::string s2 = spriteTypeToStat(special2Type);
	if (!s2.empty())
		_special2 = GameStatsManager::getStat(s2) - special2Count;
	else
		special2Type = 0;
	_special1Type = special1Type;
	_special2Type = special2Type;
	_counterCount = 0;

	// one counter row per currency: "%i" label (anchor (1, 1), scale 0.6, (0, -30 i), z 10), its icon (z 3) at
	// label + (15, -0.5 - labelH * 0.6 / 2); the fly target is the icon in layer space
	auto makeRow = [&](int shown, Color32 labelColor, Label*& labelOut) -> Vec2 {
		labelOut = Label::createWithBMFont(bigFont, fmt::format("{}", shown));
		_counterNode->addChild(labelOut, 10);
		labelOut->setAnchorPoint({1.f, 1.f});
		labelOut->setScale(0.6f);
		labelOut->setColor(labelColor);
		labelOut->setPosition(0.f, (float)(-30 * _counterCount));
		++_counterCount;
		const float lh = labelOut->getContentSize().height * labelOut->getScale();
		return labelOut->getPosition() + Vec2(15.f, -0.5f - lh * 0.5f);
	};
	// keyEffect.plist at the icon (z 100 in the counter node): 8 particles, life 1 +- 0.2, posVar (12, 10), grouped. Setters identified (tentative)
	// from the cocos2d-x 2.2 CCParticleSystem vtable: +744 setTotalParticles, +480 setLife, +488 setLifeVar, +472 setPosVar, +776 setPositionType.
	auto keyEffect = [&](Vec2 pos, Color32 c1, Color32 c2) {
		auto ps = ParticleSystemQuad::create("keyEffect.plist");
		if (!ps) return;
		ps->setTotalParticles(8);
		ps->setStartColor(colorF(c1.r, c1.g, c1.b));
		ps->setEndColor(colorF(c2.r, c2.g, c2.b));
		ps->setStartColorVar(ax::Color(0.f, 0.f, 0.f, 0.f));
		ps->setEndColorVar(ax::Color(0.f, 0.f, 0.f, 0.f));
		ps->setLife(1.f);
		ps->setLifeVar(0.2f);
		ps->setPosVar(Vec2(12.f, 10.f));
		_counterNode->addChild(ps, 100);
		ps->setPosition(pos);
		ps->setPositionType(ParticleSystem::PositionType::GROUPED);
		ps->resetSystem();
	};
	auto tint = [](Label* l, Color32 a, Color32 b) {
		l->runAction(RepeatForever::create(Sequence::create(TintTo::create(0.3f, a.r, a.g, a.b), TintTo::create(0.3f, b.r, b.g, b.b), nullptr)));
	};
	if (orbs > 0)
	{
		const Vec2 ip = makeRow(_orbs, Color32(150, 255, 255), _orbsLabel);
		auto icon = Sprite::createWithSpriteFrameName("currencyOrbIcon_001.png");
		_counterNode->addChild(icon, 3);
		icon->setPosition(ip);
		_orbsTarget = counterPos + ip;
		_orbsSprite = icon;
		tint(_orbsLabel, Color32(0, 255, 255), Color32(150, 255, 255));
		keyEffect(ip, Color32(0, 200, 255), Color32(0, 0, 150));
	}
	if (stars > 0)
	{
		const Vec2 ip = makeRow(_stars, Color32(255, 200, 0), _starsLabel);
		auto icon = Sprite::createWithSpriteFrameName("GJ_bigStar_001.png");
		icon->setScale(0.5f);
		_counterNode->addChild(icon, 3);
		icon->setPosition(ip);
		_starsTarget = counterPos + ip;
		_starsSprite = icon;
		tint(_starsLabel, Color32(255, 255, 0), Color32(255, 200, 0));
		keyEffect(ip, Color32(255, 255, 0), Color32(200, 0, 0));
	}
	if (moons > 0)
	{
		const Vec2 ip = makeRow(_moons, Color32(0, 255, 255), _moonsLabel);
		auto icon = Sprite::createWithSpriteFrameName("GJ_bigMoon_001.png");
		icon->setScale(0.5f);
		_counterNode->addChild(icon, 3);
		icon->setPosition(ip);
		_moonsTarget = counterPos + ip;
		_moonsSprite = icon;
		tint(_moonsLabel, Color32(0, 255, 255), Color32(0, 200, 255));
		keyEffect(ip, Color32(0, 255, 255), Color32(0, 0, 200));
	}
	if (diamonds > 0)
	{
		const Vec2 ip = makeRow(_diamonds, Color32(255, 255, 255), _diamondsLabel);
		auto icon = Sprite::createWithSpriteFrameName("GJ_bigDiamond_001.png");
		icon->setScale(0.5f);
		_counterNode->addChild(icon, 3);
		icon->setPosition(ip);
		_diamondsTarget = counterPos + ip;
		_diamondsSprite = icon;
		keyEffect(ip, Color32(255, 255, 255), Color32(150, 255, 255));
	}
	if (special1Type > 0)
	{
		const Vec2 ip = makeRow(_special1, Color32(255, 255, 255), _special1Label);
		_special1Label->setTag(special1Type);
		if (auto icon = CurrencySprite::create(special1Type, true))
		{
			_counterNode->addChild(icon, 3);
			icon->setPosition(ip);
			icon->setScale(special1Type == 9 ? 0.65f : 0.5f);
			_special1Sprite = icon;
		}
		_special1Target = counterPos + ip;
	}
	if (special2Type > 0)
	{
		const Vec2 ip = makeRow(_special2, Color32(255, 255, 255), _special2Label);
		_special2Label->setTag(special2Type);
		if (auto icon = CurrencySprite::create(special2Type, true))
		{
			_counterNode->addChild(icon, 3);
			icon->setPosition(ip);
			icon->setScale(special2Type == 9 ? 0.65f : 0.5f);
			_special2Sprite = icon;
		}
		_special2Target = counterPos + ip;
	}

	// the counters slide in from above: EaseInOut(MoveTo(time / 2), rate 2)
	_counterNode->setPosition(counterPos + Vec2(0.f, (float)(30 * (_counterCount - 1) + 40)));
	_counterNode->runAction(EaseInOut::create(MoveTo::create(time * 0.5f, counterPos), 2.f));

	// the fly objects, staggered by time * 0.2 per earlier currency
	const float step = time * 0.2f;
	createObjects(1, orbs, start, 0.f);
	createObjects(2, stars, start, orbs > 0 ? step : 0.f);
	createObjects(15, moons, start, orbs > 0 ? step : 0.f);
	int k = (moons > 0) + (stars > 0) + (orbs > 0);
	createObjects(3, diamonds, start, step * (float)k);
	if (diamonds > 0)
		++k;
	float d2 = (step * (float)k + 0.1f) * time;
	float d1 = d2;
	if (special1Type == 9)
		d1 += 0.2f;
	if (special2Type == 9)
		d2 += 0.2f;
	if (special1Type)
		createObjects(special1Type, special1Count, start, d1);
	if (special2Type)
		createObjects(special2Type, special2Count, start, d2);
	_initDone = true;
	scheduleUpdate();
	return true;
}

// CurrencyRewardLayer::createObjectsFull (:538637-539200; PC 0xa1c30) for the currency types (the
// createUnlockObject path - a given sprite flying to the top-right corner - is not ported: unused here).
void CurrencyRewardLayer::createObjects(int type, int count, Vec2 start, float delay)
{
	if (count <= 0)
		return;
	const bool straightUp = count == 1 || !(type == 1 || type == 2 || type == 3 || type == 15);
	float baseDelay = _time;
	float spread = _time * 0.3f;
	float scale = 0.8f;
	float partSize = 1.f;
	Vec2 target;
	Color32 pStart{255, 255, 255}, pEnd{255, 255, 255};
	Node* batch = _normalBatch;
	if (type == 1)
	{
		batch = _additiveBatch;
		partSize = 0.7f;
		pStart = {0, 200, 255};
		pEnd = {0, 50, 255};
		target = _orbsTarget;
		if (count <= 9)
		{
			spread = 0.2f;
			baseDelay = 0.8f;
			scale = 1.f;
		}
		else if (count <= 20)
			scale = 1.f;
		else if (count <= 30)
			scale = 0.95f;
		else if (count <= 50)
		{
			spread = 0.4f;
			scale = 0.95f;
		}
		else if (count <= 100)
		{
			spread = 0.5f;
			scale = 0.9f;
		}
		else if (count <= 200)
		{
			spread = 0.6f;
			scale = 0.9f;
		}
		else if (count <= 300)
		{
			spread = 0.7f;
			scale = 0.8f;
		}
		else if (count <= 400)
		{
			spread = 0.8f;
			scale = 0.8f;
		}
		else
		{
			spread = 0.9f;
			scale = 0.8f;
		}
	}
	else if (type == 2)
	{
		target = _starsTarget;
		scale = 0.7f;
		pStart = {255, 255, 0};
		pEnd = {255, 150, 0};
	}
	else if (type == 15)
	{
		target = _moonsTarget;
		scale = 0.7f;
		pStart = {100, 255, 255};
		pEnd = {0, 255, 255};
	}
	else if (type == 3)
	{
		target = _diamondsTarget;
		scale = 0.6f;
		partSize = 1.4f;
		pStart = {255, 255, 255};
		pEnd = {150, 255, 255};
	}
	else
	{
		target = (_special2Type && type == _special2Type) ? _special2Target : _special1Target;
		if (type == 9)
		{
			scale = 1.f;
			pStart = {255, 255, 255};
			pEnd = {0, 0, 0};
		}
		// (the shard colours are not ported: no shard sprite exists in OpenDash)
	}

	const float t0 = baseDelay + _time * 0.1f + delay;
	std::vector<CurrencySprite*> made;
	int trails = 0;
	for (int i = 1; i <= std::min(count, 60); i++)
	{
		const float rx = rnd01(), ry = rnd01();
		const Vec2 spawn = start + Vec2((rx + rx - 1.f) * 10.f, (ry + ry - 1.f) * 10.f);
		auto s = CurrencySprite::create(type, false);
		if (!s)
			return;
		batch->addChild(s);
		if (type == 1)
			s->setBlendFunc(BlendFunc::ADDITIVE);
		if (s->_glow)
		{
			_additiveBatch->addChild(s->_glow, -10);
			setAdditiveRecursive(s->_glow);
			s->_glow->setPosition(spawn);
			s->_follower = s->_glow;   // addFollower; +517 = 0: the scale does not follow
		}
		s->setScale(scale);
		s->setPositionWithFollower(spawn);
		s->_yVel = (rnd01() * 3.f + 0.f) * 4.f;
		const float xv = rnd01() * 5.f;
		const float sign = rnd01();
		s->_xVel = xv * (sign <= 0.5f ? -1.f : 1.f);
		s->_timer = t0 + rnd01() * spread;
		if (type != 1)
		{
			const float r = rnd01();
			s->setRotationWithFollower((r + r - 1.f) * 30.f);
		}
		const float rt = rnd01();
		s->_target = target + Vec2((rt + rt - 1.f) * 10.f, 0.f);
		if (straightUp)
			s->_yVel = (rnd01() * 0.2f + 2.5f) * 4.f;
		_objects.pushBack(s);
		made.push_back(s);
		if (trails <= 19)
		{
			++trails;
			// the fireball trail (z -1); the +744 / +480 / +488 / +776 setters are identified from the cocos2d-x 2.2
			// CCParticleSystem vtable order (tentative).
			if (auto ps = ParticleSystemQuad::create("fireballEffect.plist"))
			{
				ps->setTotalParticles(40);
				ps->setStartSize(ps->getStartSize() * partSize);
				ps->setEndSize(ps->getEndSize() * 0.1f);
				ps->setStartSizeVar(0.f);
				ps->setEndSizeVar(0.f);
				ps->setStartColor(colorF(pStart.r, pStart.g, pStart.b));
				ps->setEndColor(colorF(pEnd.r, pEnd.g, pEnd.b));
				ps->setStartColorVar(ax::Color(0.f, 0.f, 0.f, 0.f));
				ps->setEndColorVar(ax::Color(0.f, 0.f, 0.f, 0.f));
				ps->setLife(rnd01() * 0.2f + 0.2f);
				ps->setLifeVar(0.f);
				ps->setPositionType(ParticleSystem::PositionType::FREE);
				ps->setAutoRemoveOnFinish(false);
				addChild(ps, -1);
				ps->retain();
				s->_particle = ps;
				ps->setPosition(spawn);
			}
		}
	}
	// beyond 60 sprites: a random one carries the rest, growing by 0.1 up to scale 3
	for (int i = 60; i < count && !made.empty(); i++)
	{
		CurrencySprite* s = made[(size_t)GameToolbox::randomInt(0, (int)made.size() - 1)];
		++s->_count;
		if (s->getScale() < 3.f)
			s->setScale(s->getScale() + 0.1f);
	}
	if (!_explosionPlayed || _initDone)
	{
		_explosionPlayed = true;
		Color32 c1{255, 255, 255}, c2{150, 255, 255};
		if (type == 1 || type == 15)
		{
			c1 = {0, 255, 255};
			c2 = {0, 150, 255};
		}
		else if (type == 2)
		{
			c1 = {255, 255, 0};
			c2 = {255, 150, 0};
		}
		// explodeEffect.plist, grouped, z 99, auto-remove; speed x 0.8 (+520 / +524 getSpeed / setSpeed,
		// tentative identification), start size x 0.5, end size x 0.1
		if (auto ps = ParticleSystemQuad::create("explodeEffect.plist"))
		{
			ps->setPositionType(ParticleSystem::PositionType::GROUPED);
			addChild(ps, 99);
			ps->setPosition(start);
			ps->setAutoRemoveOnFinish(true);
			ps->setStartColor(colorF(c1.r, c1.g, c1.b));
			ps->setEndColor(colorF(c2.r, c2.g, c2.b));
			ps->setStartColorVar(ax::Color(0.f, 0.f, 0.f, 0.f));
			ps->setEndColorVar(ax::Color(0.f, 0.f, 0.f, 0.f));
			if (ps->getEmitterMode() == ParticleSystem::Mode::GRAVITY)
				ps->setSpeed(ps->getSpeed() * 0.8f);
			ps->setStartSize(ps->getStartSize() * 0.5f);
			ps->setEndSize(ps->getEndSize() * 0.1f);
			ps->resetSystem();
		}
		// CCCircleWave::create(10, 110, 0.3, fadeIn false, easeOut true) (PC 0xa2848), filled, colour C1, z 9
		if (auto cw = CircleWave::create(0.3f, Color32(c1.r, c1.g, c1.b, 255), 10.f, 110.f, false, true, 2.f, true))
		{
			cw->setPosition(start);
			addChild(cw, 9);
		}
	}
}

// CurrencyRewardLayer::pulseSprite (:537501): unless tag 99 runs, EaseOut(ScaleTo(0.08, s * 1.5), 1.8) then
// EaseIn(ScaleTo(0.08, s), 1.8)
void CurrencyRewardLayer::pulseSprite(Node* sprite)
{
	if (!sprite || sprite->getActionByTag(99))
		return;
	const float s = sprite->getScale();
	auto seq = Sequence::create(EaseOut::create(ScaleTo::create(0.08f, s * 1.5f), 1.8f), EaseIn::create(ScaleTo::create(0.08f, s), 1.8f), nullptr);
	seq->setTag(99);
	sprite->runAction(seq);
}

// incrementCount / incrementStarsCount / ... (:537759-537999)
void CurrencyRewardLayer::incrementCount(Label* label, Node* icon, int& shown, int count)
{
	if (!label)
		return;
	shown += count;
	pulseSprite(icon);
	label->setString(fmt::format("{}", shown));
}

// CurrencyRewardLayer::update (:537999-538266; PC 0xa2940)
void CurrencyRewardLayer::update(float dt)
{
	_elapsed += dt;
	const float f = dt * 60.f;
	const auto win = Director::getInstance()->getVisibleSize();
	const float top = win.height - 6.f;
	const float right = win.width - 6.f;
	for (ssize_t i = 0; i < _objects.size();)
	{
		CurrencySprite* s = _objects.at(i);
		const Vec2 p = s->getPosition();
		s->_timer -= dt;
		if (s->_timer > 0.f)
		{
			// free flight under gravity, bouncing off the screen edges
			s->_yVel -= f * 0.4f;
			Vec2 n = p + Vec2(s->_xVel * f, s->_yVel * f);
			auto bounce = [s]() { return (s->_type == 2 || s->_type == 15) ? -0.9f : -(0.6f + rnd01() * 0.3f); };
			if (n.y > top)
			{
				n.y = top;
				s->_yVel *= bounce();
			}
			else if (n.y < 6.f)
			{
				n.y = 6.f;
				s->_yVel *= bounce();
				if (s->_yVel < 4.f)
				{
					const float r = rnd01();
					s->_yVel = r + r + 4.f;
				}
			}
			if (n.x < 6.f)
			{
				n.x = 6.f;
				s->_xVel *= -0.9f;
			}
			else if (n.x > right)
			{
				n.x = right;
				s->_xVel *= -0.9f;
			}
			s->setPositionWithFollower(n);
		}
		else
		{
			const Vec2 t = s->_target;
			const float d = p.distance(t);
			if (d <= 5.f)
			{
				if (s->_particle)
				{
					s->_particle->stopSystem();
					s->_particle->removeFromParent();
					s->_particle->release();
					s->_particle = nullptr;
				}
				switch (s->_type)
				{
				case 1: incrementCount(_orbsLabel, _orbsSprite, _orbs, s->_count); break;
				case 2: incrementCount(_starsLabel, _starsSprite, _stars, s->_count); break;
				case 15: incrementCount(_moonsLabel, _moonsSprite, _moons, s->_count); break;
				case 3: incrementCount(_diamondsLabel, _diamondsSprite, _diamonds, s->_count); break;
				default:
					if (_special2Label && _special2Label->getTag() == s->_type)
						incrementCount(_special2Label, _special2Sprite, _special2, s->_count);
					else
						incrementCount(_special1Label, _special1Sprite, _special1, s->_count);
					break;
				}
				s->runAction(Sequence::create(ScaleTo::create(0.1f, 0.1f), RemoveSelf::create(), nullptr));
				if (s->_glow)
					s->_glow->runAction(Sequence::create(ScaleTo::create(0.1f, 0.1f), RemoveSelf::create(), nullptr));
				_objects.erase(i);
				continue;
			}
			// homing: k = (d / 10 + 10) / speed, a step of (t - p) / k per 60 Hz frame that never overshoots
			const float k = (d / 10.f + 10.f) / s->_speed;
			float dx = t.x - p.x, dy = t.y - p.y;
			const float sx = (dx / k) * f, sy = (dy / k) * f;
			if (!(dx > 0.f && sx > dx))
				if (dx >= 0.f || sx >= dx)
					dx = sx;
			if (!(dy > 0.f && sy > dy))
				if (dy >= 0.f || sy >= dy)
					dy = sy;
			s->setPositionWithFollower(Vec2(p.x + dx, p.y + dy));
			s->_speed += (f * 0.1f) / _time;
		}
		if (s->_particle)
			s->_particle->setPosition(s->getPosition());
		++i;
	}
	if (_objects.empty())
	{
		unscheduleUpdate();
		const int n = _counterCount - 1;
		_counterNode->runAction(Sequence::create(EaseInOut::create(ScaleTo::create(0.2f, 1.2f), 2.f),
												 EaseInOut::create(ScaleTo::create(0.2f, 1.f), 2.f),
												 EaseInOut::create(MoveBy::create(((float)n * 0.1f + 0.5f) * _time, Vec2(0.f, (float)(30 * n + 50))), 2.f),
												 CallFunc::create([this]() { removeFromParentAndCleanup(true); }), nullptr));
		if (_delegate)
			_delegate(this);
	}
}
