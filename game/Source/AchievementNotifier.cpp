#include "AchievementNotifier.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "GJItemIcon.h"
#include "TextArea.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Layer.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/scene/Scene.h"
#include "axmol/ui/Scale9Sprite.h"

using namespace ax;

// =============================== AchievementBar ===============================

AchievementBar* AchievementBar::create(const char* title, const char* desc, const char* icon, bool quest)
{
	auto ret = new AchievementBar();
	if (ret->init(title, desc, icon, quest))
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

namespace
{
	// the "<type>_<id>" icon names: GD splits at every '_' and keeps every piece but an empty last one (:370271-370290)
	std::vector<std::string> splitIcon(const std::string& s)
	{
		std::vector<std::string> parts;
		size_t start = 0;
		while (true)
		{
			const size_t at = s.find('_', start);
			std::string piece = s.substr(start, at == std::string::npos ? std::string::npos : at - start);
			if (!piece.empty() || start != s.size())
				parts.push_back(std::move(piece));
			if (at == std::string::npos)
				break;
			start = at + 1;
		}
		return parts;
	}
}

// AchievementBar::init (2.2081 0x806c0; gd-ida-decomp.cpp :370069)
bool AchievementBar::init(const char* title, const char* desc, const char* icon, bool quest)
{
	if (!Node::init())
		return false;

	auto winSize = Director::getInstance()->getVisibleSize();
	_layerColor = LayerColor::create(Color32(0, 0, 0, 0), 0.f, 0.f);
	addChild(_layerColor);
	_layerColor->setPosition(winSize.width * 0.5f, 40.f);

	_bg = ui::Scale9Sprite::create(GameToolbox::getTextureString(quest ? "GJ_square02.png" : "GJ_square01.png"),
								   Rect(0.f, 0.f, 80.f, 80.f));
	_bg->setContentSize({300.f, 80.f});
	_layerColor->addChild(_bg, 1);

	_achievementGlowSprite = Sprite::createWithSpriteFrameName("achievementGlow_001.png");
	_achievementGlowSprite->setScale(4.f);
	_layerColor->addChild(_achievementGlowSprite, -1);
	_achievementGlowSprite->setBlendFunc(BlendFunc::ADDITIVE);   // {GL_SRC_ALPHA, GL_ONE}

	const Vec2 iconPos(40.f, 40.f);
	_bg2 = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_001.png"), Rect(0.f, 0.f, 80.f, 80.f));
	_bg2->setContentSize({300.f, 80.f});
	_layerColor->addChild(_bg2, 100);
	_bg2->setPosition(_bg->getPosition());
	_bg2->setOpacity(0);
	_bg2->setBlendFunc(BlendFunc::ADDITIVE);   // CCScale9Sprite::setBlendAdditive(true)

	// (measured only: the icon column's width)
	auto playerSquare = Sprite::createWithSpriteFrameName("playerSquare_001.png");

	Node* iconNode = nullptr;
	std::string unlocked;               // "Unlocked new %s!": the description of an item unlock
	const char* descText = nullptr;
	float iconY = 0.f;
	if (!quest)
	{
		if (icon)
		{
			auto parts = splitIcon(icon);
			if (parts.size() > 1)
			{
				const std::string& type = parts[0];
				const int id = std::atoi(parts[1].c_str());   // (CCString::intValue)
				int unlockType = 1;
				const char* name = "Icon";
				if (type == "ship") unlockType = 4, name = "Ship";
				else if (type == "ball") unlockType = 5, name = "Ball";
				else if (type == "bird") unlockType = 6, name = "UFO", iconY = -8.f;
				else if (type == "dart") unlockType = 7, name = "Wave";
				else if (type == "robot") unlockType = 8, name = "Robot";
				else if (type == "spider") unlockType = 9, name = "Spider";
				else if (type == "death") unlockType = 11, name = "Death Effect";
				else if (type == "special") unlockType = 10, name = "Trail";
				else if (type == "color") unlockType = 2, name = "Main Color";
				else if (type == "color2") unlockType = 3, name = "Secondary Color";
				else if (type == "swing") unlockType = 13, name = "Swing";
				else if (type == "jetpack") unlockType = 14, name = "Jetpack";
				else if (type == "shipfire") unlockType = 15, name = "Ship Fire";
				unlocked = fmt::format("Unlocked new {}!", name);
				descText = unlocked.c_str();
				iconNode = GJItemIcon::create(unlockType, id, Color32(175, 175, 175, 255), Color32(255, 255, 255, 255),
											  false, false, true);
				if (iconNode)
					iconNode->setAnchorPoint({0.5f, 0.5f});   // (GD's GJItemIcon is a CCSprite: centred)
			}
		}
	}
	else
	{
		if (auto spr = icon ? Sprite::createWithSpriteFrameName(icon) : nullptr)
		{
			spr->setScale(30.f / spr->getContentSize().width);
			iconNode = spr;
		}
		descText = desc;
	}
	if (!iconNode)
		iconNode = Sprite::createWithSpriteFrameName("GJ_achImage_001.png");
	iconNode->setPosition(iconPos);
	_layerColor->addChild(iconNode, 3);
	_achievementSprite = iconNode;

	auto textNode = Node::create();
	_layerColor->addChild(textNode, 2);

	const float titleScale = quest ? 0.8f : 0.7f;
	_titleLabel = Label::createWithBMFont(GameToolbox::getTextureString(quest ? "goldFont.fnt" : "bigFont.fnt"), title);
	textNode->addChild(_titleLabel);
	_titleLabel->setAnchorPoint({0.f, 0.5f});
	_titleLabel->setScale(titleScale);
	if (_titleLabel->getContentSize().width > 200.f)
		_titleLabel->setScale(200.f / _titleLabel->getContentSize().width);
	_titleLabel->setScale(std::min(titleScale, _titleLabel->getScale()));

	_achievementDescription = TextArea::create(descText ? descText : desc, "chatFont.fnt", 1.f, 200.f, {0.f, 1.f}, 20.f);
	textNode->addChild(_achievementDescription);
	_achievementDescription->setAnchorPoint({0.f, 0.5f});
	_achievementDescription->setPosition(0.f, 5.f);
	_achievementDescription->_lineHeight = 16.f;   // (m_height, after the text is laid out)

	// title above, description below, the pair centred on the bar
	const float titleH = _titleLabel->getContentSize().height;
	const float descH = _achievementDescription->getContentSize().height + 17.f;
	const float mid = (titleH + descH) * 0.5f;
	_titleLabel->setPosition(0.f, 1.f + (mid - titleH * 0.5f) + 2.f + (quest ? 2.5f : 0.f));
	_achievementDescription->setPosition(0.f + 1.f, ((15.f - (mid - descH * 0.5f)) + -1.f) - 1.f);

	playerSquare->setScale(1.f);
	if (!quest)
		iconNode->setScale(1.f);
	const float half = playerSquare->getScale() * playerSquare->getContentSize().width * 0.5f;
	const float textW = std::max(_titleLabel->getContentSize().width * _titleLabel->getScale(),
								 _achievementDescription->getMaxWidth());
	iconNode->setPosition(half - (half + textW + 5.f + 30.f) * 0.5f, iconY);
	textNode->setPosition(iconNode->getPositionX() + 30.f, 0.f);
	_offsetUnused = 86.f;
	return true;
}

// AchievementBar::show (2.2081 0x81c70; :370669)
void AchievementBar::show()
{
	auto director = Director::getInstance();
	Scene* scene = _nextScene ? _nextScene : director->getRunningScene();
	const int highest = GameToolbox::getHighestChildZ(scene);
	scene->addChild(this, highest + 1 > 999 ? highest + 1 : 1000);

	_layerColor->setScale(1.2f);
	_layerColor->runAction(EaseInOut::create(ScaleTo::create(0.4f, 1.f), 2.f));
	auto winSize = director->getVisibleSize();
	_layerColor->setPosition(winSize.width * 0.5f, (winSize.height - 40.f) - 8.f);
	_layerColor->runAction(Sequence::create(
		DelayTime::create(3.2f),
		CallFunc::create([] { AchievementNotifier::sharedState()->achievementDisplayFinished(); }), nullptr));

	runAction(Sequence::create(DelayTime::create(2.4f), EaseIn::create(FadeOut::create(0.8f), 2.f), nullptr));

	_bg2->setOpacity(255);
	_bg2->runAction(EaseInOut::create(FadeOut::create(0.9f), 1.8f));

	_achievementGlowSprite->setOpacity(0);
	_achievementGlowSprite->runAction(Sequence::create(EaseInOut::create(FadeIn::create(0.35f), 2.f),
													   DelayTime::create(0.5f),
													   EaseInOut::create(FadeOut::create(2.4f), 2.f), nullptr));
}

// AchievementBar::setOpacity (2.2081 0x81ef0; :369987)
void AchievementBar::setOpacity(uint8_t opacity)
{
	_bg->setOpacity(opacity);
	_achievementSprite->setOpacity(opacity);
	_titleLabel->setOpacity(opacity);
	_achievementDescription->setOpacity(opacity);
}

// =============================== AchievementNotifier ===============================

namespace
{
	AchievementNotifier* s_notifier = nullptr;
	int s_shownInRun = 0;   // DAT_1406c2e70: bars shown since the queue was last empty (the sound rises with it)
}

// AchievementNotifier::sharedState (2.2081 0x3ab00): created once, never released
AchievementNotifier* AchievementNotifier::sharedState()
{
	if (!s_notifier)
	{
		s_notifier = new AchievementNotifier();
		s_notifier->init();
	}
	return s_notifier;
}

// AchievementNotifier::init (0x3abb0)
bool AchievementNotifier::init()
{
	_achievementBarArray.clear();
	return true;
}

// AchievementNotifier::notifyAchievement (0x3abe0)
void AchievementNotifier::notifyAchievement(const char* title, const char* desc, const char* icon, bool quest)
{
	if (auto bar = AchievementBar::create(title, desc, icon, quest))
		_achievementBarArray.pushBack(bar);
	if (!_activeAchievementBar)
		showNextAchievement();
}

// AchievementNotifier::showNextAchievement (0x3acc0)
void AchievementNotifier::showNextAchievement()
{
	if (_achievementBarArray.empty())
	{
		s_shownInRun = 0;
		return;
	}
	GameToolbox::playEffect("achievement_01.ogg", 0.3f, (float)s_shownInRun * 0.05f + 1.f);
	s_shownInRun++;
	_activeAchievementBar = _achievementBarArray.front();
	_activeAchievementBar->retain();
	_achievementBarArray.erase(0);
	if (_nextScene)
		_activeAchievementBar->_nextScene = _nextScene;
	_activeAchievementBar->show();
}

// AchievementNotifier::achievementDisplayFinished (0x3ae20)
void AchievementNotifier::achievementDisplayFinished()
{
	if (_activeAchievementBar)
	{
		_activeAchievementBar->removeFromParent();
		_activeAchievementBar->release();
		_activeAchievementBar = nullptr;
	}
	showNextAchievement();
}

// AchievementNotifier::willSwitchToScene (Windows inline; :21549): the bar showing goes along to the new scene
void AchievementNotifier::willSwitchToScene(Scene* scene)
{
	_nextScene = scene;
	if (_activeAchievementBar && _activeAchievementBar->getParent() != _nextScene)
	{
		_activeAchievementBar->retain();
		_activeAchievementBar->removeFromParentAndCleanup(false);
		_nextScene->addChild(_activeAchievementBar, 105);
		_activeAchievementBar->release();
		_activeAchievementBar->resume();
	}
}
