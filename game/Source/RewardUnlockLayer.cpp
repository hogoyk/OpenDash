#include "RewardUnlockLayer.h"
#include "GameToolbox/rand.h"

#include <cstdlib>

#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"
#include "fmt/format.h"

#include "CurrencyRewardLayer.h"
#include "GDMenu.h"
#include "GJItemIcon.h"
#include "MenuItemSpriteExtra.h"
#include "RewardsPage.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

RewardUnlockLayer* RewardUnlockLayer::create(int type, RewardsPage* page)
{
	auto pRet = new RewardUnlockLayer();
	if (pRet->init(type, page))
	{
		pRet->autorelease();
		return pRet;
	}
	delete pRet;
	return nullptr;
}

RewardUnlockLayer::~RewardUnlockLayer()
{
	AX_SAFE_RELEASE(_rewardItem);
	AX_SAFE_RELEASE(_rewardsPage);
}

// init (0x5636c0)
bool RewardUnlockLayer::init(int type, RewardsPage* page)
{
	if (!PopupLayer::init())
		return false;
	// FLAlertLayer::init(0): the shade starts clear and fades to 150
	setOpacity(0);
	const Vec2 winV = Director::getInstance()->getVisibleSize(); const Size win(winV.x, winV.y);

	// the panel: GJ_square02 (GJ_square06 for type > 5), 340 x 220, z -1, coloured for types 6..9
	Color32 col(255, 255, 255);
	float hue = 0.f;
	if (type == 6)
		col = Color32(13, 68, 104);
	else if (type == 7)
		col = Color32(51, 101, 74), hue = -50.f;
	else if (type == 8)
		col = Color32(73, 34, 94), hue = 80.f;
	else if (type == 9)
		col = Color32(50, 37, 56);
	auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString(type > 5 ? "GJ_square06.png" : "GJ_square02.png"),
									   Rect(0.f, 0.f, 80.f, 80.f));
	bg->setColor(col);
	bg->setOpacity(0);   // after the colour: setColor(Color32) also sets the alpha
	bg->setContentSize({340.f, 220.f});
	_mainLayer->addChild(bg, -1);
	bg->setPosition(win.width * 0.5f, win.height * 0.5f);
	bg->runAction(FadeIn::create(0.2f));
	_backgroundObjects.pushBack(bg);
	if (type > 5)
	{
		auto bg2 = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square07.png"), Rect(0.f, 0.f, 80.f, 80.f));
		bg2->setOpacity(0);
		bg2->setContentSize({340.f, 220.f});
		_mainLayer->addChild(bg2, -2);
		bg2->setPosition(win.width * 0.5f, win.height * 0.5f);
		bg2->runAction(FadeIn::create(0.2f));
		_backgroundObjects.pushBack(bg2);
	}
	runAction(FadeTo::create(0.2f, 150));

	// the corners: rewardCorner_001 at (+-145, +-85), z 8. GD draws them as CCSpriteGrayscale for type 9 and as
	// CCSpriteWithHue (hue -50 / 80 degrees for types 7 / 8) otherwise - neither sprite class is ported, so plain sprites
	(void)hue;
	for (int i = 0; i < 4; i++)
	{
		auto corner = Sprite::createWithSpriteFrameName("rewardCorner_001.png");
		_mainLayer->addChild(corner, 8);
		_backgroundObjects.pushBack(corner);
		float x = 145.f, y = 85.f;
		if (i == 0)
			x = -145.f, y = -85.f;
		else if (i == 1)
		{
			x = -145.f;
			corner->setScaleY(corner->getScaleY() * -1.f);
		}
		else if (i == 2)
		{
			corner->setScaleX(corner->getScaleX() * -1.f);
			corner->setScaleY(corner->getScaleY() * -1.f);
		}
		else if (i == 3)
		{
			y = -85.f;
			corner->setScaleX(corner->getScaleX() * -1.f);
		}
		corner->setPosition(win.width * 0.5f + x, win.height * 0.5f + y);
		corner->setOpacity(0);   // (CCFadeIn starts from 0 in cocos2d-x 2; Axmol's fades from the current opacity)
		corner->runAction(FadeIn::create(0.2f));
	}

	_rewardsPage = page;
	AX_SAFE_RETAIN(page);
	_chestType = type;
	_chestSprite = GJChestSprite::create(type);
	_mainLayer->addChild(_chestSprite, 2);
	const Vec2 rest(win.width * 0.5f, win.height * 0.5f - 20.f);
	_chestSprite->setPosition(rest + Vec2(0.f, win.height + _chestSprite->getContentSize().height));
	_chestSprite->runAction(EaseBounceOut::create(MoveTo::create(1.0f, rest)));
	runAction(Sequence::create(DelayTime::create(0.36f), CallFunc::create([this]() { playDropSound(); }), nullptr));

	auto shadow = Sprite::createWithSpriteFrameName("chest_shadow_001.png");
	const float s = type == 1 ? 0.8f : 1.0f;
	shadow->setPosition(rest + Vec2(0.f, s * -48.f));
	_mainLayer->addChild(shadow, 1);
	shadow->setOpacity(0);
	shadow->setScale(2.0f);
	shadow->runAction(FadeTo::create(0.4f, 90));
	shadow->runAction(EaseBounceOut::create(ScaleTo::create(1.0f, s * 0.95f)));

	_chestSprite->runAction(Sequence::create(DelayTime::create(1.2f), MoveBy::create(0.05f, Vec2(-4.f, 0.f)),
											 MoveBy::create(0.05f, Vec2(4.f, 0.f)), MoveBy::create(0.05f, Vec2(-4.f, 0.f)),
											 MoveBy::create(0.05f, Vec2(4.f, 0.f)), MoveBy::create(0.05f, Vec2(-4.f, 0.f)),
											 MoveBy::create(0.05f, Vec2(4.f, 0.f)), DelayTime::create(0.2f),
											 CallFunc::create([this]() { step2(); }), nullptr));

	_closeBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_deleteBtn_001.png"), [this](Node*) { onClose(); });
	_closeBtn->setSizeMult(1.6f);
	_rewardBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_rewardBtn_001.png"), [this](Node*) { onClose(); });
	_rewardBtn->setSizeMult(1.6f);
	_menu = GDMenu::createWithItems({_closeBtn, _rewardBtn});
	_mainLayer->addChild(_menu, 10);
	_closeBtn->setEnabled(false);
	_closeBtn->setVisible(false);
	_rewardBtn->setEnabled(false);
	_rewardBtn->setVisible(false);
	_closeBtn->setPosition(_menu->convertToNodeSpace(Vec2((win.width * 0.5f - 170.f) + 10.f, (win.height * 0.5f + 110.f) - 10.f)));
	_rewardBtn->setPosition(_menu->convertToNodeSpace(Vec2(win.width * 0.5f, (win.height * 0.5f - 110.f) + 0.f)));

	_wrongLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Something went wrong...");
	_mainLayer->addChild(_wrongLabel);
	_wrongLabel->setScale(0.6f);
	_wrongLabel->setPosition(win.width * 0.5f, win.height * 0.5f - 90.f);
	_wrongLabel->setVisible(false);

	runAction(Sequence::create(DelayTime::create(10.0f), CallFunc::create([this]() { connectionTimeout(); }), nullptr));
	return true;
}

// showCollectReward (0x564410)
bool RewardUnlockLayer::showCollectReward(GJRewardItem* item)
{
	if (!item)
		return false;
	AX_SAFE_RELEASE(_rewardItem);
	_rewardItem = item;
	item->retain();
	if (item->_unk && item->_rewardType != _chestType)
		return false;
	_closeBtn->setVisible(false);
	_closeBtn->setEnabled(false);
	_wrongLabel->setVisible(false);
	_rewardCollected = true;
	if (_animationPlayed)
		playRewardEffect();
	return true;
}

// connectionTimeout (0x5644d0): 10 s without a reward -> the close button and "Something went wrong..."
void RewardUnlockLayer::connectionTimeout()
{
	if (_rewardCollected)
		return;
	_closeBtn->setVisible(true);
	_closeBtn->setEnabled(true);
	_wrongLabel->setVisible(true);
}

void RewardUnlockLayer::playDropSound() { GameToolbox::playEffect("chestLand.ogg"); }

// step2 (0x5645d0): chestOpen01.ogg, the chest opens (state 3), step3 after 0.3 s
void RewardUnlockLayer::step2()
{
	GameToolbox::playEffect("chestOpen01.ogg");
	_chestSprite->switchToState(3, false);
	runAction(Sequence::create(DelayTime::create(0.3f), CallFunc::create([this]() { step3(); }), nullptr));
}

// step3 (0x5646d0)
void RewardUnlockLayer::step3()
{
	_animationPlayed = true;
	if (_rewardCollected)
		playRewardEffect();
}

// playRewardEffect (0x5646f0)
void RewardUnlockLayer::playRewardEffect()
{
	const int chestType = _rewardItem->_rewardType;
	if (chestType == 7)
		GameToolbox::playEffect("chest07.ogg");
	else if (chestType == 8)
		GameToolbox::playEffect("chest08.ogg");
	// type 9: MusicDownloadManager::pathForSFX(9470) through playEffectAdvanced (pitch 0.9..1.1, volume 0.7) - the SFX
	// library is not ported
	_chestSprite->switchToState(4, false);

	const auto& objs = _rewardItem->_rewardObjects;
	int orbs = 0, diamonds = 0, items = 0;
	for (auto o : objs)
		if (o->_specialRewardItem == 7)
			orbs += o->_total;
	for (auto o : objs)
		if (o->_specialRewardItem == 8)
			diamonds += o->_total;
	for (auto o : objs)
		if (o->_specialRewardItem == 9)
			items += o->_total;

	// the first two shard / key rewards (types 1..6, 10..15); the loop stops at the second
	int type1 = 0, count1 = 0, type2 = 0, count2 = 0;
	for (auto o : objs)
	{
		const int t = o->_specialRewardItem;
		if (!((t >= 1 && t <= 6) || (t >= 10 && t <= 15)))
			continue;
		if (type1 == 0)
		{
			type1 = t;
			count1 = o->_total;
			continue;
		}
		type2 = t;
		count2 = o->_total;
		break;
	}
	// CurrencySprite::rewardToSpriteType (0x13edf0): 1..6 -> 4..9, 10..14 -> 10..14, 15 -> 16, else 0
	auto toSprite = [](int t) {
		if (t >= 1 && t <= 6) return t + 3;
		if (t >= 10 && t <= 14) return t;
		if (t == 15) return 16;
		return 0;
	};
	const int sprite1 = toSprite(type1), sprite2 = toSprite(type2);
	const bool weekly = _rewardItem->_rewardType == 3;

	if (items > 0)
		GameToolbox::playEffect("reward01.ogg");
	else if (sprite1 == 16 || sprite2 == 16)
	{
		GameToolbox::playEffect("gold01.ogg");
		GameToolbox::playEffect("goldKey.ogg");
	}
	else if (sprite1 == 9 || sprite2 == 9)
	{
		GameToolbox::playEffect("gold01.ogg");
		GameToolbox::playEffect("secretKey.ogg");
	}
	else if (sprite1 != 0)
	{
		GameToolbox::playEffect("magicExplosion.ogg");
		GameToolbox::playEffect("crystal01.ogg");
	}
	else if (diamonds > 0)
		GameToolbox::playEffect("gold02.ogg");
	else if (orbs > 0)
	{
		GameToolbox::playEffect("gold01.ogg");
		GameToolbox::playEffect("magicExplosion.ogg");
	}

	const Vec2 chestPos = _chestSprite->getPosition();
	auto currency = CurrencyRewardLayer::create(orbs, 0, 0, diamonds, sprite1, count1, sprite2, count2, chestPos, weekly ? 1 : 0,
												_unkFloat, 1.0f);
	// the items also fly in GD (CurrencyRewardLayer::createObjectsFull(0, 1, GJItemIcon, chest, 0.4)); OpenDash's
	// CurrencyRewardLayer has no sprite objects - not ported
	if (currency)
	{
		addChild(currency, 100);
		currency->_delegate = [this](CurrencyRewardLayer* l) { currencyWillExit(l); };
	}

	const Vec2 winV = Director::getInstance()->getVisibleSize(); const Size win(winV.x, winV.y);
	// two rewards of the same type share the first label
	bool secondLabel = type2 > 0;
	int labelCount1 = count1;
	if (type1 > 0 && type2 > 0 && type1 == type2)
	{
		secondLabel = false;
		labelCount1 += count2;
	}
	// the label slots: 0 per item, then 1 (orbs), 3 (diamonds), 9998 (first shard / key), 9999 (second)
	std::vector<int> slots;
	std::vector<GJRewardObject*> itemObjs;
	if (items > 0)
		for (auto o : objs)
			if (o->_specialRewardItem == 9)
			{
				itemObjs.push_back(o);
				slots.push_back(0);
			}
	if (orbs > 0)
		slots.push_back(1);
	if (diamonds > 0)
		slots.push_back(3);
	if (type1 > 0)
		slots.push_back(9998);
	if (secondLabel)
		slots.push_back(9999);

	const int n = (int)slots.size();
	Vec2 p[6];
	Vec2 base(win.width * 0.5f, win.height * 0.5f + 68.f);
	if (n == 1)
		p[0] = base;
	else if (n == 2)
	{
		base.x += -45.f;
		p[0] = base;
		p[1] = base + Vec2(90.f, 0.f);
	}
	else if (n == 3)
	{
		base.x += -75.f;
		p[0] = base + Vec2(0.f, -10.f);
		p[1] = base + Vec2(75.f, 10.f);
		p[2] = base + Vec2(150.f, -10.f);
	}
	else
	{
		base.y += -5.f;
		base.x += -109.5f;
		p[0] = base + Vec2(0.f, -15.f);
		p[1] = base + Vec2(73.f, 15.f);
		p[2] = base + Vec2(146.f, 15.f);
		p[3] = base + Vec2(219.f, -15.f);
		p[4] = base + Vec2(219.f, -70.f);
		p[5] = base + Vec2(0.f, -70.f);
	}
	size_t itemIndex = 0;
	for (int i = 0; i < n; i++)
	{
		const Vec2 pos = p[i < 5 ? i : 5];
		float delay = (float)i * 0.2f + 0.5f;
		const int slot = slots[i];
		if (slot == 1)
			playLabelEffect(orbs, 1, nullptr, pos, delay);
		else if (slot == 3)
			playLabelEffect(diamonds, 3, nullptr, pos, delay);
		else if (slot == 9998)
			playLabelEffect(labelCount1, sprite1, nullptr, pos, delay);
		else if (slot == 9999)
			playLabelEffect(count2, sprite2, nullptr, pos, delay);
		else if (slot == 0)
		{
			auto o = itemObjs[itemIndex++];
			auto icon = GJItemIcon::create(o->_unlockType, o->_itemID, Color32(175, 175, 175), Color32(255, 255, 255), false, false, true);
			if (n <= 1)
				delay = 2.2f;
			playLabelEffect(1, 0, icon, pos, delay);
		}
	}

	if (_rewardItem->_rewardType > 5)
	{
		// the panel shakes: rewardType steps of a jump within (type * 0.1 + 3) every 0.03 s, then back
		const Vec2 origin = _mainLayer->getPosition();
		const int steps = _rewardItem->_rewardType;
		const float r = (float)steps * 0.1f + 3.0f;
		Vector<FiniteTimeAction*> seq;
		for (int i = 0; i < steps; i++)
		{
			const int ry = GameToolbox::crand();
			const int rx = GameToolbox::crand();
			const Vec2 d((((float)rx / 32767.f + (float)rx / 32767.f) - 1.f) * r, (((float)ry / 32767.f + (float)ry / 32767.f) - 1.f) * r);
			seq.pushBack(MoveTo::create(0.f, origin + d));
			seq.pushBack(DelayTime::create(0.03f));
		}
		seq.pushBack(MoveTo::create(0.f, origin));
		_mainLayer->runAction(Sequence::create(seq));
		// type 8 also draws a lightning bolt (FUN_140048270, colour (255, 0, 255), width 5) from the top: not ported
	}

	runAction(Sequence::create(DelayTime::create(1.5f), CallFunc::create([this]() { showCloseButton(); }), nullptr));
}

// showCloseButton (0x565de0): the reward button appears, its sprite fading in over 1 s
void RewardUnlockLayer::showCloseButton()
{
	_rewardBtn->setVisible(true);
	_rewardBtn->setEnabled(true);
	auto img = _rewardBtn->getSprite();
	img->setOpacity(0);
	img->runAction(FadeIn::create(1.0f));
}

// playLabelEffect (0x565e60): icon + "+count" bounce in (scale 3 -> 1 over 0.3 s after `delay`). Icons by type: 1 orb (1.2),
// 3 diamond (0.65), 4..8 / 10..14 shards (0.7, shadow), 9 / 16 keys (0.9, shifted); 2, 15 and others only with a given sprite (1.2)
void RewardUnlockLayer::playLabelEffect(int count, int type, Node* sprite, Vec2 position, float delay)
{
	std::string frame;
	float scale = 1.2f;
	bool shard = false;
	Vec2 labelOffset, spriteOffset;
	switch (type)
	{
	case 1: frame = "currencyOrbIcon_001.png"; break;
	case 3: frame = "GJ_bigDiamond_001.png"; scale = 0.65f; break;
	case 4: frame = "fireShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 5: frame = "iceShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 6: frame = "poisonShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 7: frame = "shadowShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 8: frame = "lavaShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 10: frame = "shard0201ShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 11: frame = "shard0202ShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 12: frame = "shard0203ShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 13: frame = "shard0204ShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 14: frame = "shard0205ShardBig_001.png"; scale = 0.7f; shard = true; break;
	case 9:
	case 16:
		frame = type == 9 ? "GJ_bigKey_001.png" : "GJ_bigGoldKey_001.png";
		scale = 0.9f;
		labelOffset = Vec2(-7.f, 0.f);
		spriteOffset = Vec2(0.f, -0.5f);
		break;
	default:
		if (!sprite)
			return;
		break;
	}

	auto node = Node::create();
	_mainLayer->addChild(node, 10);
	Node* icon = sprite ? sprite : Sprite::createWithSpriteFrameName(frame);
	Sprite* shadow = nullptr;
	if (shard)
	{
		shadow = Sprite::createWithSpriteFrameName(type <= 8 ? "shardShadow_001.png" : "shard2Shadow_001.png");
		icon->addChild(shadow, -1);
		shadow->setPosition(icon->convertToNodeSpace(Vec2::zero) + Vec2(0.f, 1.f));
	}
	node->addChild(icon);
	icon->setScale(scale);
	Label* label = nullptr;
	if (!sprite)
	{
		icon->setPosition(15.f, 0.f);
		label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("+{}", count));
		label->setAnchorPoint({1.f, 0.5f});
		node->addChild(label);
		label->setPosition(-2.f, -16.f);
		label->setPosition(icon->getPosition() + Vec2(-15.f, 0.f) + labelOffset);
		label->setScale(0.7f);
		GameToolbox::limitLabelWidth(label, 40.f, 0.7f, 0.f);
	}
	icon->setPosition(icon->getPosition() + spriteOffset);
	node->setPosition(position);
	node->setScale(3.0f);
	node->runAction(Sequence::create(DelayTime::create(delay), EaseBounceOut::create(ScaleTo::create(0.3f, 1.0f)), nullptr));
	// (then labelEnterFinishedO after delay + 0.2 s: an empty function)
	icon->setOpacity(0);
	if (label)
		label->setOpacity(0);
	icon->runAction(Sequence::create(DelayTime::create(delay), FadeIn::create(0.3f), nullptr));
	if (label)
		label->runAction(Sequence::create(DelayTime::create(delay), FadeIn::create(0.3f), nullptr));
	if (shadow)
	{
		shadow->setOpacity(0);
		shadow->runAction(Sequence::create(DelayTime::create(delay), FadeIn::create(0.3f), nullptr));
	}
}

// currencyWillExit (0x566ef0): the menu (+0x228) setVisible(true)
void RewardUnlockLayer::currencyWillExit(CurrencyRewardLayer*)
{
	if (_menu)
		_menu->setVisible(true);
}

// onClose (0x566f00)
void RewardUnlockLayer::onClose()
{
	if (_rewardsPage && _rewardsPage->_openLayer == this)
		_rewardsPage->_openLayer = nullptr;
	removeFromParentAndCleanup(true);
}
