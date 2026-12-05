#include "GauntletLayer.h"
#include "WindowLayout.h"

#include <algorithm>
#include <chrono>
#include <fmt/format.h>
#include <map>

#include "GDMenu.h"
#include "GJGameLevel.h"
#include "GameManager.h"
#include "GameLevelManager.h"
#include "GameStatsManager.h"
#include "GauntletLevelButton.h"
#include "GauntletNode.h"
#include "GauntletSelectLayer.h"
#include "LevelInfoLayer.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "OnlineUI.h"
#include "TextArea.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/scene/Scene.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"
#include "GameToolbox/nodes.h"

USING_NS_AX;

namespace
{
	// GauntletLayer::init (2.209 0x2f8570): game_bg_%02d_001 art from the switch in FUN_1402f8350 (jump table 0x2f8478, one entry
	// per gauntlet id 1..62, clamped to 1..59; ids outside the table use 1)
	const int kBackgroundForGauntlet[62] = {
		14, 18, 14, 17, 14, 19, 14, 12, 17, 9, 9, 15, 8, 12, 16, 23, 21, 44, 31, 14, 42, 52, 51, 26, 21, 25,
		23, 24, 31, 19, 16, 30, 29, 17, 29, 28, 23, 18, 26, 33, 37, 43, 19, 31, 15, 27, 17, 32, 11, 38, 33,
		22, 45, 44, 23, 17, 27, 39, 33, 32, 28, 14,
	};

	int backgroundForGauntlet(int id)
	{
		int bg = (id >= 1 && id <= 62) ? kBackgroundForGauntlet[id - 1] : 1;
		return std::max(1, std::min(bg, 59));
	}

	// setupGauntlet's switch on the gauntlet id (2.209 0x2f91d0): the height of the name
	// label above the button centre (label y = value + 40). Ids with no case keep the initial 12 (57) or 0.
	float labelOffsetForGauntlet(int id)
	{
		switch (id)
		{
		case 16:
		case 30: return 3.f;
		case 17:
		case 28:
		case 35:
		case 41:
		case 49: return 4.f;
		case 18: return 1.f;
		case 19:
		case 50: return 5.f;
		case 22: return 20.f;
		case 25:
		case 32:
		case 39:
		case 40:
		case 42: return 6.f;
		case 26: return 7.f;
		case 27:
		case 37:
		case 44:
		case 45: return 2.f;
		case 31:
		case 60: return 11.f;
		case 36: return 18.f;
		case 38:
		case 46:
		case 47:
		case 48: return 8.f;
		case 43:
		case 51:
		case 52:
		case 53:
		case 54:
		case 59: return 16.f;
		case 55:
		case 56: return 13.f;
		case 57: return 12.f;
		case 58: return 17.f;
		default: return 0.f;
		}
	}

	// GameStatsManager::hasCompletedGauntletLevel / hasCompletedLevel for a gauntlet level ("g_<id>")
	bool gauntletLevelCompleted(GJGameLevel* level)
	{
		return GameStatsManager::hasCompletedKey("g_" + std::to_string(level->_levelID));
	}

	// the "unlocked" flag GD keeps on the saved level (GJGameLevel +0x2ca, set by unlockActiveItem)
	bool gauntletLevelUnlocked(GJGameLevel* level)
	{
		return GameManager::getInstance()->get<bool>("gl_unlock_" + std::to_string(level->_levelID));
	}

	void setGauntletLevelUnlocked(GJGameLevel* level)
	{
		GameManager::getInstance()->set<bool>("gl_unlock_" + std::to_string(level->_levelID), true);
		GameStatsManager::save();
	}

	// GameLevelManager's stored online results: 3600 s (getStoredOnlineLevels / isTimeValid)
	struct StoredLevels
	{
		std::chrono::steady_clock::time_point stamp;
		std::vector<GJGameLevel*> levels;
	};
	std::map<int, StoredLevels> s_storedGauntletLevels;
	// layers waiting on the getGJLevels21 request of a gauntlet id (the first one sent it)
	std::map<int, std::vector<std::pair<std::shared_ptr<bool>, GauntletLayer*>>> s_gauntletWaiters;
	constexpr auto kStoredLevelsLifetime = std::chrono::seconds(3600);
}

ax::Scene* GauntletLayer::scene(int gauntletID)
{
	auto scene = ax::Scene::create();
	scene->addChild(GauntletLayer::create(gauntletID));
	return WindowLayout::rebuildable(scene, [gauntletID] { return GauntletLayer::scene(gauntletID); });
}

GauntletLayer* GauntletLayer::create(int gauntletID)
{
	auto ret = new (std::nothrow) GauntletLayer();
	if (ret && ret->init(gauntletID))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

GauntletLayer::~GauntletLayer()
{
	*_alive = false;
}

// GauntletLayer::init (2.209 0x2f8570)
bool GauntletLayer::init(int gauntletID)
{
	if (!ax::Node::init())
		return false;
	_gauntletID = gauntletID;
	const Size win = Director::getInstance()->getCanvasSize();
	const float W = win.width, H = win.height;
	const float sL = OnlineUI::screenLeft(), sT = OnlineUI::screenTop();

	// game_bg art: LINEAR filtering, REPEAT wrap; anchor (0,0), scale = getScreenScaleFactorMax, colour
	// 0x4c4c4c, at (0,-20), z -1
	if (auto bg = Sprite::create(GameToolbox::getTextureString(fmt::format("game_bg_{:02}_001.png", backgroundForGauntlet(gauntletID)))))
	{
		bg->getTexture()->setTexParameters({.minFilter = ax::rhi::SamplerFilter::LINEAR,
											.magFilter = ax::rhi::SamplerFilter::LINEAR,
											.sAddressMode = ax::rhi::SamplerAddressMode::REPEAT,
											.tAddressMode = ax::rhi::SamplerAddressMode::REPEAT});
		bg->setAnchorPoint({0.f, 0.f});
		bg->setScale(std::max(W / 480.f, H / 320.f));
		bg->setColor({76, 76, 76});
		bg->setPosition({0.f, -20.f});
		addChild(bg, -1);
	}

	// "<name> Gauntlet" in goldFont, yellow, with the black shadow copy (2 right, 4 down, opacity 100)
	const std::string title = GauntletNode::nameForType(gauntletID) + " Gauntlet";
	auto label = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
	addChild(label, 2);
	label->setPosition({W * 0.5f, H - 22.f});
	label->setColor({255, 255, 0});
	auto shadow = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
	addChild(shadow, 0);
	shadow->setPosition(label->getPosition() + Vec2(2.f, -4.f));
	shadow->setColor({0, 0, 0});
	shadow->setOpacity(100);

	// back button: GJ_arrow_01_001 with sizeMult 1.6 at (screenLeft+25, screenTop-22)
	auto backBtn = MenuItemSpriteExtra::create(Sprite::createWithSpriteFrameName("GJ_arrow_01_001.png"),
											   [this](Node*) { onBack(); });
	backBtn->setSizeMult(1.6f);
	auto backMenu = GDMenu::create();
	backMenu->addChild(backBtn);
	addChild(backMenu, 2);
	backMenu->setPosition({sL + 25.f, sT - 22.f});

	// loading circle (grey 100,100,100; hidden until the levels are requested) and the failure text
	_loading = LoadingCircle::create();
	addChild(_loading, 105);
	if (auto circle = _loading->getCircle())
		circle->setColor({100, 100, 100});
	_loading->setVisible(false);

	_error = TextArea::create("Something went wrong\nplease try again later", "bigFont.fnt", 1.f, 600.f, {0.5f, 1.f}, 20.f);
	_error->setPosition({W * 0.5f, H * 0.5f + 10.f});
	_error->setScale(0.6f);
	addChild(_error, 10);
	_error->setVisible(false);

	// GameLevelManager::getStoredOnlineLevels("gauntlet_<id>"): fresh results are used as they are
	if (auto it = s_storedGauntletLevels.find(gauntletID); it != s_storedGauntletLevels.end() &&
		std::chrono::steady_clock::now() - it->second.stamp < kStoredLevelsLifetime)
	{
		setupGauntlet(it->second.levels);
		return true;
	}

	// GameLevelManager::getGauntletLevels (2.209 0x22f630): getGJLevels21.php "&gauntlet=<id>&secret=...", one request per
	// gauntlet id (isDLActive): a layer opened while it is in flight waits on the same callback
	_loading->setVisible(true);
	auto& waiters = s_gauntletWaiters[gauntletID];
	waiters.emplace_back(_alive, this);
	if (waiters.size() > 1)
		return true;

	std::string post = GameToolbox::getBasePostString();
	post += fmt::format("&gauntlet={}&secret={}", gauntletID, GameToolbox::kGJSecret);
	GameToolbox::executeHttpRequest(
		"http://www.boomlings.com/database/getGJLevels21.php", post, ax::network::HttpRequest::Type::POST,
		[gauntletID](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			std::vector<GJGameLevel*> levels;
			bool failed = true;
			auto str = GameToolbox::getResponse(response);
			if (str && *str != "-1")
			{
				// the level records come before the first '#' (GameLevelManager::handleLevelsResponse)
				failed = false;
				auto glm = GameLevelManager::getInstance();
				for (auto rec : GameToolbox::splitByDelimStringView(str->substr(0, str->find('#')), '|'))
				{
					GJGameLevel* level = GJGameLevel::createWithResponse(rec);
					if (!level)
						continue;
					level->_levelCreator = glm->userNameForUserID(level->_playerID);
					level->_accountID = glm->accountIDForUserID(level->_playerID);
					levels.push_back(glm->saveLevel(level));
				}
				s_storedGauntletLevels[gauntletID] = {std::chrono::steady_clock::now(), levels};
			}
			// answer every layer that asked for this gauntlet while the request was in flight
			auto pending = std::move(s_gauntletWaiters[gauntletID]);
			s_gauntletWaiters.erase(gauntletID);
			for (auto& [waiterAlive, layer] : pending)
			{
				if (!*waiterAlive)
					continue;
				if (failed)
					layer->loadLevelsFailed();
				else
					layer->loadLevelsFinished(levels);
			}
		});
	return true;
}

// loadLevelsFinished (2.209 0x2f8d60)
void GauntletLayer::loadLevelsFinished(const std::vector<GJGameLevel*>& levels)
{
	_loading->setVisible(false);
	setupGauntlet(levels);
}

// loadLevelsFailed (2.209 0x2f8fa0): the failure text instead of the loading circle
void GauntletLayer::loadLevelsFailed()
{
	_loading->setVisible(false);
	_error->setVisible(true);
}

// GauntletLayer::setupGauntlet (2.209 0x2f91d0). Five levels on a zig-zag: level i at centre + ((i-2)*90, +50 odd / -50 even), an even
// button 6 lower; eight dots (uiDot_001, grey 0.7 / 0.6 alpha, pop in when pending) from the previous button to each level after the first.
void GauntletLayer::setupGauntlet(const std::vector<GJGameLevel*>& levels)
{
	// only a pack of exactly 5 levels, and only once
	if (levels.size() != 5 || !_levels.empty())
		return;
	_levels = levels;

	const Size win = Director::getInstance()->getCanvasSize();
	auto menu = GDMenu::create();
	addChild(menu, 2);

	const Vec2 centre{win.width * 0.5f, win.height * 0.5f - 12.f};
	// the leading run of completed levels (hasCompletedGauntletLevel): level N unlocks when N-1 is completed
	int completed = 0;
	while (completed < 5 && gauntletLevelCompleted(_levels[completed]))
		completed++;

	const float labelOffset = labelOffsetForGauntlet(_gauntletID);
	const std::string frame = GauntletNode::frameForType(_gauntletID);
	const Vec2 dots[9] = {{-2.f, -1.f}, {10.f, 2.5f}, {21.f, 11.5f}, {25.f, 26.f}, {20.5f, 41.f},
						  {15.f, 56.f}, {10.5f, 71.f}, {14.5f, 85.5f}, {25.f, 96.f}};

	Vec2 prev;   // the previous level's button position
	for (int i = 0; i < 5; i++)
	{
		GJGameLevel* level = _levels[i];
		const bool odd = (i & 1) != 0;
		const bool completedLevel = gauntletLevelCompleted(level);
		// the next level after the completed run waits for its unlock animation until the flag is set
		const bool pending = i == completed && i != 0 && !gauntletLevelUnlocked(level);
		const bool locked = i > completed || pending;

		const Vec2 pos = centre + Vec2((float)(i - 2) * 90.f, odd ? 50.f : -50.f);
		const Vec2 buttonPos = pos + Vec2(0.f, odd ? 0.f : -6.f);

		// the level button: GauntletSprite inside a CCMenuItemSpriteExtra (sizeMult 1.2, tag = index)
		auto button = GauntletLevelButton::create(_gauntletID);
		button->toggleLockedSprite(locked);
		auto item = MenuItemSpriteExtra::create(button, [this](Node* n) { onLevel(_levels[n->getTag()]); });
		item->setScaleMultiplier(1.2f);   // +0x190
		item->setSizeMult(1.2f);   // +0x174
		item->setTag(i);
		menu->addChild(item);
		item->setPosition(OnlineUI::toMenu(menu, buttonPos));
		item->setEnabled(!locked);

		const Vec2 half{button->getContentSize().width * 0.5f, button->getContentSize().height * 0.5f};

		// silhouette (z -1): the island at (0,-10), scale 1.2, black, opacity 75
		auto silhouetteHolder = Node::create();
		silhouetteHolder->setPosition(half);
		button->addChild(silhouetteHolder, -1);
		if (auto sil = Sprite::createWithSpriteFrameName(frame))
		{
			silhouetteHolder->addChild(sil, -1);
			sil->setPosition({0.f, -10.f});
			sil->setScale(1.2f);
			sil->setColor({0, 0, 0});
			sil->setOpacity(75);
		}

		// info (z 1): name, star count and the completed / skull badges, only for levels up to the pending one
		auto info = Node::create();
		info->setPosition(half);
		button->addChild(info, 1);
		if (i <= completed)
		{
			auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), level->_levelName);
			info->addChild(name, 3);
			GameToolbox::limitLabelWidth(name, odd ? 120.f : 80.f, 0.5f, 0.f);
			name->setPosition({0.f, labelOffset + 40.f});

			// the star count (GD's secured stars difference) with GJ_bigStar_001, right-aligned at (-4,-38)
			auto count = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), std::to_string(level->_stars));
			count->setAnchorPoint({1.f, 0.5f});
			count->setScale(0.4f);
			info->addChild(count, 2);
			count->setPosition({-4.f, -38.f});

			auto star = Sprite::createWithSpriteFrameName("GJ_bigStar_001.png");
			star->setAnchorPoint({0.f, 0.5f});
			star->setScale(0.4f);
			info->addChild(star, 2);
			star->setPosition({-4.f, -38.f});

			if (completedLevel)
			{
				auto check = Sprite::createWithSpriteFrameName("GJ_completesIcon_001.png");
				check->setAnchorPoint({0.f, 0.5f});
				info->addChild(check, 5);
				check->setScale(0.8f);
				check->setPosition({8.f, -5.f});
			}

			Sprite* skull = nullptr;
			if (i == 4)
			{
				skull = Sprite::createWithSpriteFrameName("miniSkull_001.png");
				info->addChild(skull, 4);
				skull->setScale(1.2f);
				skull->setPosition({0.f, 5.f});
			}

			if (pending)
			{
				// hidden until unlockActiveItem; the button is disabled until then, and it unlocks after 2 s
				_pendingNodes = {name, count, star};
				if (skull)
					_pendingNodes.push_back(skull);
				for (auto n : _pendingNodes)
					n->setVisible(false);
				_pendingItem = item;
				item->setEnabled(false);
				runAction(Sequence::create(DelayTime::create(2.f), CallFunc::create([this] { unlockActiveItem(); }), nullptr));
			}
		}

		// the dotted path from the previous button (even i: from this button's left, odd i: from the previous
		// button's right), eight dots, x mirrored for even i
		if (i >= 1)
		{
			const Vec2 base = odd ? prev : buttonPos;
			const Vec2 start = base + Vec2(odd ? 27.f : -27.f, -2.f);
			for (int k = 1; k <= 8; k++)
			{
				Vec2 off = dots[k];
				if (!odd)
					off.x = -off.x;
				auto dot = Sprite::createWithSpriteFrameName("uiDot_001.png");
				if (!dot)
					continue;
				addChild(dot, 1);
				const float alpha = (k & 1) == 0 ? 0.7f : 0.6f;
				const uint8_t g = (uint8_t)(int)(alpha * 255.f);
				dot->setColor({g, g, g});
				dot->setPosition(start + off);
				if (pending)
				{
					// the dot pops in: white, scaled 2.5x, bounce to its size while fading in and tinting to grey
					const float s = dot->getScale();
					dot->setScale(s * 2.5f);
					auto bounce = EaseBounceOut::create(ScaleTo::create(0.3f, s));
					auto fade = FadeIn::create(0.1f);
					auto tint = TintTo::create(0.5f, g, g, g);
					dot->setColor({255, 255, 255});
					dot->setOpacity(0);
					const int order = odd ? k : 9 - k;
					dot->runAction(Sequence::create(DelayTime::create((float)order * 0.15f + 0.65f),
													Spawn::create(bounce, fade, tint, nullptr), nullptr));
				}
			}
		}
		prev = buttonPos;
	}
}

// GauntletLayer::unlockActiveItem (2.209 0x2fa2c0): icon turns colour, hidden info shows, three additive flashes of the island +
// lock fade out, the button bounces in from 1.6, the item is enabled and the level flagged unlocked.
void GauntletLayer::unlockActiveItem()
{
	if (!_pendingItem)
		return;
	auto button = static_cast<GauntletLevelButton*>(_pendingItem->getSprite());
	if (!button)
		return;

	button->toggleLockedSprite(false);
	const Vec2 centre{button->getContentSize().width * 0.5f, button->getContentSize().height * 0.5f};
	for (auto child : button->getChildren())
		child->setPosition(centre);
	for (auto n : _pendingNodes)
		n->setVisible(true);

	const std::string frame = GauntletNode::frameForType(_gauntletID);
	for (int k = 0; k < 3; k++)
	{
		auto flash = Sprite::createWithSpriteFrameName(frame);
		auto lock = Sprite::createWithSpriteFrameName("gauntletLock_001.png");
		if (!flash || !lock)
			continue;
		flash->addChild(lock, 1);
		lock->setPosition({flash->getContentSize().width * 0.5f, flash->getContentSize().height * 0.5f});
		button->addChild(flash, 2);
		flash->setPosition(centre);
		flash->setColor({255, 255, 255});
		flash->setBlendFunc(GameToolbox::getBlending());
		lock->setBlendFunc(GameToolbox::getBlending());
		flash->runAction(FadeOut::create(0.5f));
		lock->setOpacity(200);
		lock->runAction(FadeTo::create(0.5f, 0));
	}

	const float scale = button->getScale();
	button->setScale(1.6f);
	button->runAction(EaseBounceOut::create(ScaleTo::create(0.5f, scale)));

	_pendingItem->setEnabled(true);
	setGauntletLevelUnlocked(_levels[_pendingItem->getTag()]);
	_pendingItem = nullptr;
	_pendingNodes.clear();
}

// onLevel (2.209 0x2fa250): the level's info page, like a LevelCell
void GauntletLayer::onLevel(GJGameLevel* level)
{
	Director::getInstance()->pushScene(TransitionFade::create(0.5f, LevelInfoLayer::scene(level)));
}

// onBack (2.209 0x2fa8f0): replaces the scene with GauntletSelectLayer (fade 0.5)
void GauntletLayer::onBack()
{
	Director::getInstance()->replaceScene(TransitionFade::create(0.5f, GauntletSelectLayer::scene()));
}
