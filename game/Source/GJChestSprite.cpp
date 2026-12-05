#include "GJChestSprite.h"
#include "GameToolbox/rand.h"

#include <cstdlib>

#include "fmt/format.h"
#include "axmol/2d/ParticleSystemQuad.h"
#include "axmol/2d/ActionInterval.h"
#include <axmol/2d/ActionEase.h>
#include "axmol/2d/ActionInstant.h"
#include "GameToolbox/conv.h"

USING_NS_AX;

GJChestSprite* GJChestSprite::create(int chestType)
{
	auto pRet = new (std::nothrow) GJChestSprite();
	if (pRet && pRet->init())
	{
		pRet->_chestType = chestType;
		pRet->setContentSize(Size::zero);
		pRet->switchToState(2, false);
		pRet->autorelease();
		return pRet;
	}
	AX_SAFE_DELETE(pRet);
	return nullptr;
}

void GJChestSprite::setColor(const Color32& color)
{
	Color32 c = color;
	if (_dark)
	{
		c.r = (uint8_t)(int)((float)c.r * 0.4f);
		c.g = (uint8_t)(int)((float)c.g * 0.4f);
		c.b = (uint8_t)(int)((float)c.b * 0.4f);
	}
	Sprite::setColor(c);
	if (!getChildren().empty())
		getChildren().at(0)->setColor(c);
}

void GJChestSprite::setOpacity(uint8_t opacity)
{
	Sprite::setOpacity(opacity);
	if (!getChildren().empty())
		getChildren().at(0)->setOpacity(opacity);
}

namespace
{
	// FUN_140561800: the frame name with "_001" replaced by `suffix` ("_back_001" / "_glow_001")
	std::string withSuffix(const std::string& name, const char* suffix)
	{
		std::string s = name;
		const auto p = s.rfind("_001");
		if (p != std::string::npos)
			s.replace(p, 4, suffix);
		return s;
	}

	Color c4(int r, int g, int b) { return Color((float)r / 255.f, (float)g / 255.f, (float)b / 255.f, 1.f); }
}

void GJChestSprite::switchToState(int state, bool instant)
{
	if (_spriteState == state)
		return;
	_spriteState = state;
	removeAllChildren();
	const float s = _chestType == 1 ? 0.8f : 1.0f;

	if (state == 2)
	{
		addChild(Sprite::createWithSpriteFrameName(fmt::format("chest_{:02d}_{:02d}_001.png", _chestType, 2)), 3);
		return;
	}

	if (state == 3)
	{
		const std::string name = fmt::format("chest_{:02d}_{:02d}_001.png", _chestType, 3);
		addChild(Sprite::createWithSpriteFrameName(name), 3);
		addChild(Sprite::createWithSpriteFrameName(withSuffix(name, "_back_001")), 0);
		if (instant)
			return;
		auto glow = Sprite::createWithSpriteFrameName(withSuffix(name, "_glow_001"));
		addChild(glow, 1);
		auto glow2 = Sprite::createWithSpriteFrameName(withSuffix(name, "_glow_001"));
		glow->addChild(glow2, 1);
		glow2->setPosition(glow->getContentSize().width * 0.5f, glow->getContentSize().height * 0.5f);
		glow2->setScaleX(0.8f);
		glow->setBlendFunc(GameToolbox::getBlending());
		glow2->setBlendFunc(GameToolbox::getBlending());

		auto ps = ParticleSystemQuad::create("chestOpen.plist");
		ps->setAutoRemoveOnFinish(true);
		addChild(ps, 4);
		// start (r, 1, b) / end colours by chest type (disasm 0x567bde-0x567cb2)
		int sr = 255, sb = 255, er = 0, eg = 255, eb = 255;
		if (_chestType == 1)
		{
			sr = 255; sb = 50; er = 255; eg = 0; eb = 0;
		}
		else if (_chestType == 3)
		{
			sr = 0; sb = 255; er = 0; eg = 0; eb = 255;
		}
		else if (_chestType == 4)
		{
			sr = 150; sb = 0; er = 0; eg = 255; eb = 0;
		}
		ps->setStartColor(Color((float)sr / 255.f, 1.f, (float)sb / 255.f, 1.f));
		ps->setEndColor(c4(er, eg, eb));
		ps->setScale(s);
		ps->setPosition(0.f, 0.f);
		ps->resetSystem();
		return;
	}

	if (state != 4)
		return;

	const std::string name = fmt::format("chest_{:02d}_{:02d}_001.png", _chestType, 4);
	addChild(Sprite::createWithSpriteFrameName(name), 4);
	addChild(Sprite::createWithSpriteFrameName(withSuffix(name, "_back_001")), 0);
	if (instant)
		return;
	auto glow = Sprite::createWithSpriteFrameName(withSuffix(name, "_glow_001"));
	addChild(glow, 1);
	glow->setBlendFunc(GameToolbox::getBlending());
	glow->runAction(RepeatForever::create(Sequence::create(EaseInOut::create(FadeTo::create(1.0f, 175), 2.0f),
														   EaseInOut::create(FadeTo::create(1.0f, 255), 2.0f), nullptr)));

	// the two shine colours, the background colour and the chestOpened particle colours by chest type (disasm
	// 0x5673a8-0x5674e1, jump table 0x567de0)
	Color32 shine1(0, 150, 255), shine2(0, 150, 255), bg(51, 68, 153);
	int pr = 0, pg = 255, pb = 255, er = 0, eg = 0;   // start (pr, pg, pb), end (er, eg, pb)
	switch (_chestType)
	{
	case 9:
		bg = Color32(39, 29, 44);
		[[fallthrough]];
	case 1:
		shine1 = Color32(255, 200, 0);
		shine2 = Color32(255, 150, 0);
		pr = 255; pg = 255; pb = 0; er = 255; eg = 100;
		break;
	case 2:
	case 5:
		shine1 = Color32(0, 200, 255);
		shine2 = Color32(0, 100, 255);
		break;
	case 3:
		break;
	case 4:
		shine1 = Color32(0, 255, 0);
		shine2 = Color32(0, 255, 50);
		pr = 150; pb = 0; er = 0; eg = 255;
		break;
	case 6:
		shine1 = Color32(0, 200, 255);
		shine2 = Color32(0, 100, 255);
		bg = Color32(10, 54, 83);
		break;
	case 7:
		shine1 = Color32(0, 255, 0);
		shine2 = Color32(0, 255, 50);
		bg = Color32(41, 81, 59);
		pr = 150; pb = 0; er = 100; eg = 255;
		break;
	case 8:
		shine1 = Color32(255, 0, 255);
		shine2 = Color32(255, 0, 255);
		bg = Color32(58, 27, 75);
		pr = 255; pg = 150; er = 255; eg = 0;
		break;
	default:
		break;
	}

	auto shineA = Sprite::createWithSpriteFrameName("shineBurst_001.png");
	addChild(shineA, 1);
	shineA->setBlendFunc(GameToolbox::getBlending());
	shineA->setPosition(0.f, -5.f);
	shineA->setScale(s * 4.0f);
	shineA->setColor(shine1);
	const float dir = (float)GameToolbox::crand() / 32767.f <= 0.5f ? -1.f : 1.f;
	shineA->runAction(RepeatForever::create(RotateBy::create(1.0f, (((float)GameToolbox::crand() / 32767.f) * 0.5f + 0.5f) * 180.f * dir)));

	auto shineB = Sprite::createWithSpriteFrameName("shineBurst_001.png");
	addChild(shineB, 1);
	shineB->setBlendFunc(GameToolbox::getBlending());
	shineB->setPosition(0.f, -5.f);
	shineB->setScale(s * 3.5f);
	shineB->setColor(shine2);
	shineB->runAction(RepeatForever::create(RotateBy::create(1.0f, (((float)GameToolbox::crand() / 32767.f) * 0.5f + 0.5f) * 180.f * -dir)));

	auto ps = ParticleSystemQuad::create("chestOpened.plist");
	ps->setAutoRemoveOnFinish(true);
	addChild(ps, 1);
	ps->setPosition(0.f, 0.f);
	ps->setStartColor(c4(pr, pg, pb));
	ps->setEndColor(c4(er, eg, pb));
	ps->setScale(s);
	ps->resetSystem();

	auto bgL = Sprite::createWithSpriteFrameName("chest_glow_bg_001.png");
	addChild(bgL, 2);
	bgL->setScale(s);
	bgL->setColor(bg);
	auto bgR = Sprite::createWithSpriteFrameName("chest_glow_bg_001.png");
	bgR->setFlippedX(true);
	addChild(bgR, 2);
	bgR->setScale(s);
	bgR->setColor(bg);

	auto square = Sprite::createWithSpriteFrameName("whiteSquare60_001.png");
	square->setPosition(0.f, s * -52.f);
	square->setScaleX(s * 5.2f);
	square->setScaleY(s * 2.2f);
	square->setColor(bg);
	addChild(square, 2);

	auto shadow = Sprite::createWithSpriteFrameName("chest_shadow_001.png");
	shadow->setPosition(0.f, s * -48.f);
	addChild(shadow, 3);
	shadow->setScale(s * 0.95f);
	shadow->setOpacity(90);
}
