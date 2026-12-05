#include "ChallengesPage.h"
#include "GameToolbox/rand.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <set>
#include <sstream>
#include <vector>

#include <fmt/format.h>

#include "AlertLayer.h"
#include "CurrencyRewardLayer.h"
#include "GDMenu.h"
#include "GameLevelManager.h"
#include "GameStatsManager.h"
#include "LoadingCircle.h"
#include "MenuItemSpriteExtra.h"
#include "axmol/2d/ActionEase.h"
#include "axmol/2d/ActionInstant.h"
#include "axmol/2d/ActionInterval.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "axmol/base/Utils.h"
#include "axmol/network/HttpClient.h"
#include "axmol/network/HttpResponse.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameToolbox/audio.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/network.h"

USING_NS_AX;

namespace
{
	// Challenge store: GameStatsManager's challenge dictionaries (2.209 getChallenge 0x2e2ef0), the completed-claim dictionary
	// (+0x330, key "c<slot><id>") and the expiry double (+0x238). Not persisted yet (GD saves them).
	struct ChallengeStore
	{
		ChallengeItemPtr active[4];
		ChallengeItemPtr queued[4];
		ChallengeItemPtr secondary[4];
		std::set<std::string> completed;
		double expiry = 0.0;   // seconds since the epoch; 0 = no timer (request needed)
	};
	ChallengeStore gStore;

	// the in-flight "get_chal" request (GameLevelManager dictionary +0x4a8 / +0x248 entry "get_chal")
	bool gChallengeRequestActive = false;

	// the GD clock used by the page: _ftime64 seconds + milliseconds / 1000
	double nowSeconds()
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count() / 1000.0;
	}

	// GameStatsManager::getChallenge(slot) etc. with the "slot" keys
	ChallengeItemPtr getChallenge(int slot) { return gStore.active[slot]; }
	ChallengeItemPtr getQueuedChallenge(int slot) { return gStore.queued[slot]; }
	ChallengeItemPtr getSecondaryQueuedChallenge(int slot) { return gStore.secondary[slot]; }

	// GameStatsManager::hasCompletedChallenge (2.209 0x2e3960): key "c%i%i" (slot, id)
	bool hasCompletedChallenge(const GJChallengeItem& item)
	{
		return gStore.completed.count(fmt::format("c{}{}", item.slot, item.id)) > 0;
	}

	// GameStatsManager::storeQueuedChallenge (2.209 0x2e2e00) / storeSecondaryQueuedChallenge
	void storeQueuedChallenge(int slot, ChallengeItemPtr item) { gStore.queued[slot] = std::move(item); }
	void storeSecondaryQueuedChallenge(int slot, ChallengeItemPtr item) { gStore.secondary[slot] = std::move(item); }

	// GameStatsManager::processChallengeQueue (2.209 0x2e3a50): the queued quest becomes the active one, the
	// secondary queued quest moves up to the queue
	void processChallengeQueue(int slot)
	{
		ChallengeItemPtr queued = gStore.queued[slot];
		ChallengeItemPtr secondary = gStore.secondary[slot];
		gStore.active[slot].reset();
		if (queued)
		{
			queued->slot = slot;
			gStore.active[slot] = queued;
			gStore.queued[slot].reset();
		}
		if (secondary)
		{
			storeQueuedChallenge(slot, secondary);
			gStore.secondary[slot].reset();
		}
	}

	// GameToolbox::getTimeString (2.209 0x6fdc0), param_3 = shortForm. Same port as DailyLevelPage.cpp.
	// NOTE: the decomp's "%imin %02dsec" branch shows only one argument; seconds come from the same remainder.
	std::string getTimeString(int seconds, bool shortForm)
	{
		const float s = (float)seconds;
		const int d = (int)std::floor(s / 86400.f);
		const float afterDays = s - (float)d * 86400.f;
		const int h = (int)std::floor(afterDays / 3600.f);
		const float afterHours = afterDays - (float)(h * 3600);
		const int m = (int)std::floor(afterHours / 60.f);
		const int sec = (int)(afterHours - (float)(m * 60));

		if (d + h + m < 1) return std::to_string(sec) + "sec";
		if (d + h < 1)
		{
			if (!shortForm)
			{
				char buf[32];
				std::snprintf(buf, sizeof(buf), "%dmin %02dsec", m, sec);
				return buf;
			}
			return std::to_string(m) + "min";
		}
		if (d < 1) return std::to_string(h) + "h " + std::to_string(m) + "min";
		return std::to_string(d) + "days " + std::to_string(h) + "h";
	}

	// ZipUtils::base64EncodeEnc (used by get_chal, 2.209 0x25bc40): base64 of (data XOR key), then the
	// URL-safe alphabet like GameLevelManager::makeChk
	std::string base64EncodeEnc(const std::string& data, const std::string& key)
	{
		std::string x = data;
		for (size_t i = 0; i < x.size(); i++) x[i] ^= key[i % key.size()];
		std::string chk = ax::utils::base64Encode(x.data(), x.size());
		for (char& c : chk) c = c == '+' ? '-' : c == '/' ? '_' : c;
		return chk;
	}

	// ZipUtils::base64DecodeEnc (2.209 onGetGJChallengesCompleted): base64 decode, then XOR with key
	std::string base64DecodeEnc(const std::string& data, const std::string& key)
	{
		std::string b64 = data;
		for (char& c : b64) c = c == '-' ? '+' : c == '_' ? '/' : c;
		const auto buf = ax::utils::base64Decode(b64);
		std::string out(buf.begin(), buf.end());
		for (size_t i = 0; i < out.size(); i++) out[i] ^= key[i % key.size()];
		return out;
	}

	std::vector<std::string> splitString(const std::string& s, char sep)
	{
		std::vector<std::string> parts;
		std::string cur;
		for (char c : s)
		{
			if (c == sep)
			{
				parts.push_back(cur);
				cur.clear();
			}
			else
			{
				cur += c;
			}
		}
		parts.push_back(cur);
		return parts;
	}

	// The get_chal check value: GameManager +0x3a0 - +0x3a4 as "%i" (2.209 0x25bc40), checked again in the reply
	// (onGetGJChallengesCompleted): set once per run in GameManager::init (GameLevelManager::sessionCheckValue)
	int challengeCheckValue() { return GameLevelManager::sessionCheckValue(); }

	// The reply salt: "%c%s%s%c%c%s" = 'o' "C36" "fpYa" 'P' 't' "dg" (2.209 DAT_1407562b8 / DAT_140756024)
	const char* kChallengeSalt = "oC36fpYaPtdg";
	const char* kChallengeKey = "19847";
	const char* kChallengesURL = "https://www.boomlings.com/database/getGJChallenges.php";

	// Quest info text (2.209 ChallengesPage::init string literal, 231 bytes)
	const char* kInfoText = "<cg>Quests</c> are small daily challenges that give <cy>rewards</c>. The type of quest is decided randomly. You can have maximum 3 active and 3 queued at a time. Queued quests are indicated by <cl>dots</c> to the right of a quest.";

	// The reward-type text / icon by challenge type (ChallengeNode::init 0x9f2c0)
	void rewardTypeInfo(int type, int goal, std::string& name, std::string& icon)
	{
		icon = "currencyOrbIcon_001.png";   // the default icon (also for unknown types)
		switch (type)
		{
		case 1:
			name = "Mana Orbs";
			icon = "currencyOrbIcon_001.png";
			break;
		case 2:
			name = goal == 1 ? "Silver Coin" : "Silver Coins";
			icon = "GJ_coinsIcon2_001.png";
			break;
		case 3:
			name = "Stars/Moons";
			icon = "GJ_starsIcon_001.png";
			break;
		default:
			name = "?";
			break;
		}
	}
}

// GJChallengeItem (2.209 create 0x2f6fc0, createFromString 0x2f6d50)

// GJChallengeItem::create (2.209 0x2f6fc0): goal / reward are the server values; the start offsets are rand()
// based (x * 1000 with x = rand() / 32767), so only the differences are meaningful
ChallengeItemPtr GJChallengeItem::create(int type, int goal, int reward, int id, const std::string& name)
{
	auto item = std::make_shared<GJChallengeItem>();
	item->type = type;
	item->id = id;
	item->name = name;
	item->goalStart = (int)(((float)GameToolbox::crand() / 32767.0f) * 1000.0f);
	item->goalCur = item->goalStart + goal;
	item->rewardStart = (int)(((float)GameToolbox::crand() / 32767.0f) * 1000.0f);
	item->rewardCur = item->rewardStart + reward;
	return item;
}

// GJChallengeItem::createFromString (2.209 0x2f6d50): "id,type,goal,reward,name", at least 5 fields
ChallengeItemPtr GJChallengeItem::createFromString(const std::string& str)
{
	const auto parts = splitString(str, ',');
	if (parts.size() <= 4)
		return nullptr;
	const int id = std::atoi(parts[0].c_str());
	const int type = std::atoi(parts[1].c_str());
	const int goal = std::atoi(parts[2].c_str());
	const int reward = std::atoi(parts[3].c_str());
	std::string name = parts[4];
	return create(type, goal, reward, id, name);
}

// ChallengeNode (2.209 init 0x9f2c0, onClaimReward 0xa03d0)

ChallengeNode* ChallengeNode::create(ChallengeItemPtr item, ChallengesPage* page, bool isNew)
{
	ChallengeNode* node = new ChallengeNode();
	if (node->init(std::move(item), page, isNew))
	{
		node->autorelease();
		return node;
	}
	delete node;
	return nullptr;
}

// ChallengeNode::init (2.209 0x9f2c0)
bool ChallengeNode::init(ChallengeItemPtr item, ChallengesPage* page, bool isNew)
{
	if (!ax::Node::init())
		return false;

	_item = item;
	_page = page;
	const bool completed = item && item->completed;

	// the panel: GJ_square02 (GJ_square03 when claimable), 300 x 70, opacity 255 (75 for an empty slot), z -1
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString(completed ? "GJ_square03.png" : "GJ_square02.png"),
										  Rect(0.f, 0.f, 80.f, 80.f));
	if (!panel)
		return false;
	panel->setOpacity(255);
	panel->setContentSize({300.f, 70.f});
	addChild(panel, -1);

	if (!item)
	{
		panel->setOpacity(75);
		// empty slot: the timer label "00:00:00" (bigFont, scale 0.5, no position)
		_timerLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), "00:00:00");
		_timerLabel->setScale(0.5f);
		addChild(_timerLabel);
		_placeholder = true;
		return true;
	}

	// the quest name (bigFont, scale 0.5, anchor (0,1), position (-140, 29))
	auto nameLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), item->name);
	addChild(nameLabel);
	nameLabel->setScale(0.5f);
	nameLabel->setAnchorPoint({0.f, 1.f});
	nameLabel->setPosition({-140.f, 29.f});

	// "Collect N name." (goldFont, scale 0.5, anchor (0,1), name position + (0,-20))
	const int goal = item->goalCur - item->goalStart;
	std::string rewardName, rewardIcon;
	rewardTypeInfo(item->type, goal, rewardName, rewardIcon);
	auto collectLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"),
												fmt::format("Collect {} {}.", goal, rewardName));
	collectLabel->setAnchorPoint({0.f, 1.f});
	collectLabel->setPosition(nameLabel->getPosition() + Vec2(0.f, -20.f));
	collectLabel->setScale(0.5f);
	addChild(collectLabel);

	// the reward icon (a sprite frame), scale 0.7, at name.pos + (scale * nameW + 14, -(scale * nameH / 2) - 1)
	auto icon = Sprite::createWithSpriteFrameName(rewardIcon);
	if (icon)
	{
		addChild(icon);
		icon->setScale(0.7f);
		const Size ns = nameLabel->getContentSize();
		const float ds = nameLabel->getScaleX();
		icon->setPosition(nameLabel->getPosition() + Vec2(ds * ns.width + 14.f, -(ds * ns.height * 0.5f) - 1.f));
	}

	// "New!" (goldFont, scale 0.6, anchor (0,0.5), (icon.x + 15, name.y - scale * nameH / 2)) for a new quest
	if (isNew)
	{
		auto newLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "New!");
		newLabel->setAnchorPoint({0.f, 0.5f});
		const Size ns = nameLabel->getContentSize();
		const float ds = nameLabel->getScaleX();
		const float iconX = icon ? icon->getPositionX() : 0.f;
		newLabel->setPosition({iconX + 15.f, nameLabel->getPositionY() - ds * ns.height * 0.5f});
		newLabel->setScale(0.6f);
		addChild(newLabel);
	}

	// the progress bar: GJ_progressBar_001 (opacity 125, scale 0.5 x 0.525, z 3, anchor (0,1), (-140,-13)),
	// with the fill (scale 0.98 x 0.78, z 1, anchor (0,0.5)) at ((w - 0.98w) / 2, barH / 2)
	auto bar = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
	if (bar)
	{
		bar->setOpacity(125);
		bar->setScaleX(0.5f);
		bar->setScaleY(0.525f);
		addChild(bar, 3);
		bar->setAnchorPoint({0.f, 1.f});
		bar->setPosition({-140.f, -13.f});

		auto fill = Sprite::create(GameToolbox::getTextureString("GJ_progressBar_001.png"));
		if (fill)
		{
			fill->setScaleX(0.98f);
			fill->setScaleY(0.78f);
			bar->addChild(fill, 1);
			fill->setAnchorPoint({0.f, 0.5f});
			const Size fs = fill->getContentSize();
			const Size bs = bar->getContentSize();
			fill->setPosition({(fs.width - fs.width * 0.98f) * 0.5f, bs.height * 0.5f});

			// the fill width = min(progress / goal * fillW, fillW) (progress = cur - start)
			const int progress = item->progressCur - item->progressStart;
			float w = ((float)progress / (float)goal) * fs.width;
			if (w > fs.width)
				w = fs.width;
			fill->setTextureRect(Rect(0.f, 0.f, w, fs.height));
		}

		// "%i / %i" (bigFont, scale 0.28, z 4) at (bar.w * 0.25, -5) from the bar
		auto progressLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"),
													 fmt::format("{} / {}", item->progressCur - item->progressStart, goal));
		progressLabel->setScale(0.28f);
		addChild(progressLabel, 4);
		const Size bs = bar->getContentSize();
		progressLabel->setPosition(bar->getPosition() + Vec2(bs.width * 0.5f * 0.5f, -5.f));
	}

	const int reward = item->rewardCur - item->rewardStart;
	if (!item->completed)
	{
		// unfinished: GJ_bigDiamond_001 (scale 0.8) at (118, 0) and "%ix" (bigFont, anchor (1,0.5), scale 0.6) at (-20, 0)
		auto diamond = Sprite::createWithSpriteFrameName("GJ_bigDiamond_001.png");
		if (diamond)
		{
			addChild(diamond);
			diamond->setScale(0.8f);
			diamond->setPosition({118.f, 0.f});
			auto rewardLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("{}x", reward));
			addChild(rewardLabel);
			rewardLabel->setAnchorPoint({1.f, 0.5f});
			rewardLabel->setScale(0.6f);
			rewardLabel->setPosition(diamond->getPosition() + Vec2(-20.f, 0.f));
		}
	}
	else
	{
		// claimable: GJ_rewardBtn_001 (scale 0.8) in a menu at (115, 0), item size mult 1.5, the menu position is the
		// claim position (ChallengeNode +0x150); the diamond icon (scale 0.6) at (70, 0) and "%ix" (scale 0.4)
		auto btnSpr = Sprite::createWithSpriteFrameName("GJ_rewardBtn_001.png");
		if (btnSpr)
		{
			btnSpr->setScale(0.8f);
			auto claimItem = MenuItemSpriteExtra::create(btnSpr, [this](Node* sender) {
				onClaimReward(static_cast<MenuItemSpriteExtra*>(sender));
			});
			claimItem->setSizeMult(1.5f);
			auto menu = GDMenu::create();
			menu->addChild(claimItem);
			addChild(menu);
			menu->setPosition({115.f, 0.f});
			_claimPos = menu->getPosition();

			auto diamond = Sprite::createWithSpriteFrameName("GJ_bigDiamond_001.png");
			if (diamond)
			{
				addChild(diamond);
				diamond->setScale(0.6f);
				diamond->setPosition({70.f, 0.f});
				auto rewardLabel = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), fmt::format("{}x", reward));
				addChild(rewardLabel);
				rewardLabel->setAnchorPoint({1.f, 0.5f});
				rewardLabel->setScale(0.4f);
				rewardLabel->setPosition(diamond->getPosition() + Vec2(-14.f, 0.f));
			}
		}
	}
	return true;
}

// ChallengeNode::onClaimReward (2.209 0xa03d0): the claim point is the node position + the claim button
// position; the claim sound is gold02.ogg; the button is hidden and disabled
void ChallengeNode::onClaimReward(MenuItemSpriteExtra* sender)
{
	const Vec2 point = getPosition() + _claimPos;
	if (_page && _item)
		_page->claimItem(_item, point);
	GameToolbox::playEffect("gold02.ogg");
	sender->setVisible(false);
	sender->setEnabled(false);
}

// ChallengesPage

ChallengesPage* ChallengesPage::create()
{
	ChallengesPage* ret = new ChallengesPage();
	if (ret->init())
	{
		ret->autorelease();
		return ret;
	}
	delete ret;
	return nullptr;
}

ChallengesPage::~ChallengesPage()
{
	*_alive = false;
}

double ChallengesPage::challengeTime()
{
	return gStore.expiry;
}

// ChallengesPage::hasNewChallenge (2.209 0x9e210): slot 1..3 has a challenge whose claimable flag (+100) is set
bool ChallengesPage::hasNewChallenge()
{
	for (int slot = 1; slot <= 3; slot++)
	{
		auto item = getChallenge(slot);
		if (item && item->completed)
			return true;
	}
	return false;
}

// ChallengesPage::init (2.209 0x9d7f0)
bool ChallengesPage::init()
{
	if (!PopupLayer::init())
		return false;

	const Size win = Director::getInstance()->getVisibleSize();
	const float w = win.width;
	const float h = win.height;

	// the panel: GJ_square01 (80x80 rect) content 420 x 280, opacity 255, z -1, at the centre
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0.f, 0.f, 80.f, 80.f));
	if (!panel)
		return false;
	panel->setOpacity(255);
	panel->setContentSize({420.f, 280.f});
	_mainLayer->addChild(panel, -1);
	panel->setPosition({w * 0.5f, h * 0.5f});

	// the four corners (dailyLevelCorner_001, z 8): (-185,-115), (-185,115) flipY, (185,115) flipX+Y, (185,-115) flipX
	for (int i = 0; i < 4; i++)
	{
		auto corner = Sprite::createWithSpriteFrameName("dailyLevelCorner_001.png");
		if (!corner)
			continue;
		_mainLayer->addChild(corner, 8);
		float dx = 185.f, dy = 115.f;
		if (i == 0)
		{
			dx = -185.f;
			dy = -115.f;
		}
		else if (i == 1)
		{
			dx = -185.f;
			corner->setFlippedY(true);
		}
		else if (i == 2)
		{
			corner->setFlippedX(true);
			corner->setFlippedY(true);
		}
		else
		{
			dy = -115.f;
			corner->setFlippedX(true);
		}
		corner->setPosition({w * 0.5f + dx, h * 0.5f + dy});
	}

	// close: GJ_closeBtn_001, item size mult 1.6, in a menu at (w/2 - 200, h/2 + 130) with z 10
	auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
	auto closeItem = MenuItemSpriteExtra::create(closeSpr, [this](Node*) { onClose(); });
	closeItem->setSizeMult(1.6f);
	_buttonMenu = GDMenu::create();
	_buttonMenu->addChild(closeItem);
	closeItem->setPosition({0.f, 0.f});
	_buttonMenu->setPosition({w * 0.5f - 210.f + 10.f, h * 0.5f + 140.f - 10.f});
	_mainLayer->addChild(_buttonMenu, 10);

	// "New quests in: 00:00:00" (goldFont, scale 0.5, anchor (0,0.5), z 20)
	_timerLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "New quests in: 00:00:00");
	_mainLayer->addChild(_timerLabel, 20);
	_timerLabel->setScale(0.5f);
	_timerLabel->setAnchorPoint({0.f, 0.5f});
	{
		const Size ls = _timerLabel->getContentSize();
		const float ls_scale = _timerLabel->getScaleX();
		_timerLabel->setPosition({w * 0.5f - ls_scale * ls.width * 0.5f, h * 0.5f - 140.f + 15.f});
	}

	schedule([this](float) { updateTimers(); }, 1.f, "updateTimers");

	// the three quest slots (no slide-in at startup)
	for (int slot = 1; slot <= 3; slot++)
		createChallengeNode(slot, false, 0.f, false);

	// the loading circle (LoadingCircle::create), its circle at (w/2, h/2 - 123) with scale 0.28, hidden
	_loading = LoadingCircle::create();
	if (_loading)
	{
		if (auto* circle = _loading->getCircle())
		{
			circle->setPosition({w * 0.5f, h * 0.5f - 140.f + 17.f});
			circle->setScale(0.28f);
		}
		_loading->setVisible(false);
		_mainLayer->addChild(_loading);
	}

	// the dots: three "..." (chatFont, scale 1.4, opacity 100, z 1) at (w/2 + 180, h/2 + 85 - 80 * i), hidden
	for (int i = 0; i < 3; i++)
	{
		auto dot = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "...");
		// ChallengesPage::init (2.209 0x9d7f0 0x9ddee): scale 1.4, colour black (ccColor3B 0,0,0), then opacity 100
		dot->setScale(1.4f);
		dot->setColor(Color32(0, 0, 0, 255));
		dot->setOpacity(100);
		_mainLayer->addChild(dot, 1);
		dot->setPosition({w * 0.5f + 210.f - 30.f, h * 0.5f + 80.f + 5.f - (float)i * 80.f});
		dot->setVisible(false);
		_dots.push_back(dot);
	}

	// the expiry check: a passed expiry is cleared; no expiry means the quests must be requested
	const double now = nowSeconds();
	if (gStore.expiry <= now)
		gStore.expiry = 0.0;
	if (gStore.expiry <= 0.0)
	{
		_timerLabel->setVisible(false);
		requestChallenges();
		if (_loading)
			_loading->setVisible(true);
	}

	// the info button ("Quests", scale 1.0) in the close menu, at the menu-space point (w/2 + 205, h/2 + 135)
	{
		auto infoSpr = Sprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
		if (infoSpr)
		{
			infoSpr->setScale(1.f);
			auto info = MenuItemSpriteExtra::create(infoSpr, [](Node*) {
				AlertLayer::create("Quests", kInfoText, "OK", 430.f, [](Node*) {})->show();
			});
			// InfoAlertButton::create (2.209 0x3cab70): the item's sizeMult is 1.5 (+0x174 = 0x3fc00000)
			info->setSizeMult(1.5f);
			_buttonMenu->addChild(info);
			info->setPosition(_buttonMenu->convertToNodeSpace(Vec2(w * 0.5f + 210.f - 5.f, h * 0.5f + 140.f - 5.f)));
		}
	}
	return true;
}

// ChallengesPage::show (2.209 0x9ed50): like CharacterColorPage::show - the main layer drops in from x = -160
// (MoveTo 0.5, EaseElasticOut 0.6), the dim fades to its opacity in 0.14 s
void ChallengesPage::show(Transitions)
{
	int z = 0;
	Node* host = popupHost(&z);
	host->addChild(this, z);

	const Vec2 p = _mainLayer->getPosition();
	_mainLayer->setPosition(-160.f, p.y);
	_mainLayer->runAction(EaseElasticOut::create(MoveTo::create(0.5f, p), 0.6f));

	const uint8_t opacity = getOpacity();
	setOpacity(0);
	runAction(FadeTo::create(0.14f, opacity));
	setVisible(true);
}

// ChallengesPage::onClose (2.209 0x9eef0)
void ChallengesPage::onClose()
{
	stopAllActions();
	unscheduleAllCallbacks();
	close();
}

// ChallengesPage::keyBackClicked (2.209 0x9ef30)
void ChallengesPage::onKeyBack()
{
	onClose();
}

// ChallengesPage::updateTimers (2.209 0x9ea40): the "New quests in" text and the placeholder timers; when the
// time runs out the loading circle shows and the quests are requested again
void ChallengesPage::updateTimers(float)
{
	if (gStore.expiry <= 0.0)
		return;

	const double now = nowSeconds();
	int remain = (int)(gStore.expiry - now);
	if (remain < 0)
		remain = 0;
	const std::string timeText = getTimeString(remain, false);
	_timerLabel->setString(fmt::format("New quests in: {}", timeText));
	for (auto& [slot, node] : _nodes)
	{
		if (node && node->_timerLabel)
			node->_timerLabel->setString(timeText);
	}

	if (remain < 1 && !_timerDisabled)
	{
		if (_loading)
			_loading->setVisible(true);
		_timerLabel->setVisible(false);
		gStore.expiry = 0.0;
		if (!_requestDisabled)
		{
			requestChallenges();
		}
		else if (_loading)
		{
			_loading->setVisible(false);
		}
	}
}

// ChallengesPage::updateDots (2.209 0x9e290): a dot is shown for each slot with a queued quest
void ChallengesPage::updateDots()
{
	for (int slot = 1; slot <= 3; slot++)
	{
		if (slot - 1 < (int)_dots.size())
			_dots[slot - 1]->setVisible(getQueuedChallenge(slot) != nullptr);
	}
}

// ChallengesPage::tryGetChallenges (2.209 0x9e5a0)
void ChallengesPage::tryGetChallenges()
{
	if (!_requestDisabled)
	{
		requestChallenges();
		return;
	}
	if (_loading)
		_loading->setVisible(false);
}

// GameLevelManager::getGJChallenges (2.209 0x25bc40): "get_chal" in flight -> nothing; otherwise POST
// getGJChallenges.php with the base post, "&world=0&gdl=0&secret=<kGJSecret>&chk=<rand5><base64(value XOR 19847)>"
void ChallengesPage::requestChallenges()
{
	if (gChallengeRequestActive)
		return;
	gChallengeRequestActive = true;

	const std::string randomPart = GameLevelManager::genRandom(5);
	const std::string chk = base64EncodeEnc(std::to_string(challengeCheckValue()), kChallengeKey);
	const std::string post = GameToolbox::getBasePostString()
		+ fmt::format("&world=0&gdl=0&secret={}&chk={}{}", GameToolbox::kGJSecret, randomPart, chk);

	auto alive = _alive;
	GameToolbox::executeHttpRequest(kChallengesURL, post, ax::network::HttpRequest::Type::POST,
		[this, alive](ax::network::HttpClient*, ax::network::HttpResponse* response) {
			if (!*alive)
				return;
			const auto body = GameToolbox::getResponse(response);
			onChallengesResponse(body ? *body : std::string());
		});
}

// GameLevelManager::onGetGJChallengesCompleted (2.209 0x25c0d0): the reply is "data|sha1", data = 5 random
// characters + base64(XOR 19847 of "id,type,goal,reward,name" entries) split on ':'
void ChallengesPage::onChallengesResponse(const std::string& response)
{
	gChallengeRequestActive = false;

	auto fail = [this]() { challengeStatusFailed(); };
	if (response == "-1")
		return fail();

	const auto parts = splitString(response, '|');
	if (parts.size() < 2)
		return fail();

	const std::string& data = parts[0];
	if (data.size() < 5)
		return fail();
	const std::string body = data.substr(5);

	// the reply hash: sha1 (hex) of body + salt must equal the second part
	const std::string digest = ax::utils::computeDigest(body + kChallengeSalt, "sha1", ax::utils::DigestPresent::Hex);
	if (digest != parts[1])
		return fail();

	const auto fields = splitString(base64DecodeEnc(body, kChallengeKey), ':');
	if (fields.size() < 9)
		return fail();

	// fields[1] is the player user id (GameManager::setPlayerUserID, not ported)
	// fields[2] must be the check value
	if (std::atoi(fields[2].c_str()) != challengeCheckValue())
		return fail();
	// fields[3] is compared with a GameManager string (not ported)
	// fields[4] must be the account value (GJAccountManager +0x168 - +0x16c: the logged-in account id)
	if (std::atoi(fields[4].c_str()) != GameToolbox::accountID())
		return fail();

	const int seconds = std::atoi(fields[5].c_str());
	const std::string slotStrings[3] = {fields[6], fields[7], fields[8]};

	for (int slot = 1; slot <= 3; slot++)
	{
		auto item = GJChallengeItem::createFromString(slotStrings[slot - 1]);
		if (!item)
			continue;
		item->slot = slot;

		auto active = getChallenge(slot);
		auto queued = getQueuedChallenge(slot);
		auto secondary = getSecondaryQueuedChallenge(slot);
		const bool completed = hasCompletedChallenge(*item);

		if (!completed && (!active || active->id < item->id) && (!queued || queued->id < item->id)
			&& (!secondary || secondary->id < item->id))
		{
			if (!active || active->completed)
			{
				if (queued)
					storeSecondaryQueuedChallenge(slot, item);
				else
					storeQueuedChallenge(slot, item);
			}
			else
			{
				storeQueuedChallenge(slot, item);
			}
		}
	}

	gStore.expiry = nowSeconds() + (double)seconds;
	challengeStatusFinished();
}

// ChallengesPage::challengeStatusFailed (2.209 0x9e4d0): retry in 5 s while no expiry is known
void ChallengesPage::challengeStatusFailed()
{
	if (gStore.expiry <= 0.0)
	{
		auto retry = CallFunc::create([this]() { tryGetChallenges(); });
		runAction(Sequence::create(DelayTime::create(5.f), retry, nullptr));
	}
	if (_loading && _requestDisabled)
		_loading->setVisible(false);
}

// ChallengesPage::challengeStatusFinished (2.209 0x9e340): rebuild the three slots (slots with a queued quest
// leave first), show the timer, reschedule the timer and the dots
void ChallengesPage::challengeStatusFinished()
{
	updateTimers();
	int shown = 0;
	for (int slot = 1; slot <= 3; slot++)
	{
		float delay = (float)shown * 0.15f;
		auto it = _nodes.find(slot);
		if (it != _nodes.end() && it->second && it->second->_placeholder && getQueuedChallenge(slot))
		{
			exitNodeAtSlot(slot, delay);
			delay += 0.5f;
		}
		if (createChallengeNode(slot, false, delay, false))
			shown++;
	}

	_timerLabel->setVisible(true);
	updateTimers();
	unschedule("updateTimers");
	schedule([this](float) { updateTimers(); }, 1.f, "updateTimers");
	if (_loading)
		_loading->setVisible(false);
	updateDots();
}

// ChallengesPage::createChallengeNode (2.209 0x9e620): the node sits at (w/2, h/2 + 85 - 80 * (slot - 1)); when it
// is slid in, it comes from the right edge (+160) after the delay
ChallengeNode* ChallengesPage::createChallengeNode(int slot, bool animate, float delay, bool)
{
	if (_nodes.count(slot))
		return nullptr;

	const Size win = Director::getInstance()->getVisibleSize();
	const Vec2 center(win.width * 0.5f, win.height * 0.5f + 80.f + 5.f + (float)(slot - 1) * -80.f);

	bool isNew = false;
	if (!getChallenge(slot))
	{
		processChallengeQueue(slot);
		isNew = true;
	}

	ChallengeNode* node = ChallengeNode::create(getChallenge(slot), this, isNew);
	if (!node)
		return nullptr;
	_mainLayer->addChild(node);
	node->setPosition(center);
	_nodes[slot] = node;

	if (!animate)
	{
		const Vec2 p = node->getPosition();
		const float right = Director::getInstance()->getVisibleOrigin().x + win.width;
		node->setPosition(right + 160.f, p.y);
		node->runAction(Sequence::create(DelayTime::create(delay),
										 EaseElasticOut::create(MoveTo::create(0.5f, p), 0.6f), nullptr));
	}
	return node;
}

// ChallengesPage::exitNodeAtSlot (2.209 0x9e950): the node slides out to x = -160 and is removed
void ChallengesPage::exitNodeAtSlot(int slot, float delay)
{
	auto it = _nodes.find(slot);
	if (it == _nodes.end() || !it->second)
		return;
	ChallengeNode* node = it->second;
	const float y = node->getPositionY();
	auto removeNode = CallFunc::create([node]() { node->removeFromParent(); });
	node->runAction(Sequence::create(DelayTime::create(delay),
									 EaseElasticIn::create(MoveTo::create(0.5f, Vec2(-160.f, y)), 1.2f),
									 removeNode, nullptr));
	_nodes.erase(it);
}

// ChallengesPage::claimItem (2.209 0x9ef80): the reward is counted once per completed quest (key "c<slot><id>"),
// added to the diamonds stat ("13"), animated from the claim point, then the slot is refilled from the queue
void ChallengesPage::claimItem(ChallengeItemPtr item, Vec2 point)
{
	if (!item)
		return;
	const int reward = item->rewardCur - item->rewardStart;

	if (item->completed && !hasCompletedChallenge(*item))
	{
		gStore.completed.insert(fmt::format("c{}{}", item->slot, item->id));
		GameStatsManager::incrementStat("13", reward, false);
	}

	// GD: the first claim creates the CurrencyRewardLayer (0, 0, 0, reward) at z 14 and later claims add to it with
	// createObjectsFull(layer, 3, reward, 0). STUB: that is private, so each later claim shows its own burst.
	(void)point;
	if (!_rewardLayer)
	{
		_rewardLayer = CurrencyRewardLayer::create(0, 0, reward);
		addChild(_rewardLayer, 14);
	}
	else
	{
		auto burst = CurrencyRewardLayer::create(0, 0, reward);
		addChild(burst, 14);
	}

	const int slot = item->slot;
	exitNodeAtSlot(slot, 0.f);
	processChallengeQueue(slot);
	createChallengeNode(slot, false, 0.5f, false);
	updateTimers();
	updateDots();
}
