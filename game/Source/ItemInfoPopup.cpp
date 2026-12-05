#include "ItemInfoPopup.h"
#include "GameToolbox/rand.h"

#include <cmath>
#include <cstdlib>
#include <map>
#include <new>
#include <string>
#include <utility>
#include <fmt/format.h>

#include "AchievementManager.h"
#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJItemIcon.h"
#include "GameStatsManager.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "MenuItemSpriteExtra.h"
#include "ProfilePage.h"
#include "SmokeRegistry.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

// ItemInfoPopup::create (0x3841e0)
ItemInfoPopup* ItemInfoPopup::create(int itemID, int unlockType)
{
	auto ret = new (std::nothrow) ItemInfoPopup();
	if (ret && ret->init(itemID, unlockType))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// ItemInfoPopup::nameForUnlockType (0x3863b0): by unlock type; type 12 (item) is named by the item id
std::string ItemInfoPopup::nameForUnlockType(int itemID, int unlockType)
{
	switch (unlockType)
	{
	case 1: return "Cube";
	case 2: return "Main Color";
	case 3: return "Secondary Color";
	case 4: return "Ship";
	case 5: return "Ball";
	case 6: return "UFO";
	case 7: return "Wave";
	case 8: return "Robot";
	case 9: return "Spider";
	case 10: return "Trail";
	case 11: return "Death Effect";
	case 12: break;   // item: named by id below
	case 13: return "Swing";
	case 14: return "Jetpack";
	case 15: return "Ship Fire";
	default: return "NA";
	}
	switch (itemID)
	{
	case 4: return "Master Emblem";
	case 6: return "The Path of Fire";
	case 7: return "The Path of Ice";
	case 8: return "The Path of Poison";
	case 9: return "The Path of Shadow";
	case 10: return "The Path of Lava";
	case 11: return "The Path of Earth";
	case 12: return "The Path of Blood";
	case 13: return "The Path of Metal";
	case 14: return "The Path of Light";
	case 15: return "The Path of Souls";
	case 16: return "Music Customizer";
	case 17: return "Music Unlocker";
	default: return "Item";
	}
}

namespace
{
// GD's rand() is MSVC's: 0..32767
int gdRand()
{
	return GameToolbox::crand() & 0x7fff;
}

// GameStatsManager::createStoreItems (0x2d7220): every addStoreItem (StoreItemUnlocks.inc)
struct StoreRow
{
	int index, itemID, unlockType, price, shop;
};
const StoreRow kStoreItems[] = {
#include "StoreItemUnlocks.inc"
};

const std::map<std::pair<int, int>, int>& iconCredits()
{
	static const std::map<std::pair<int, int>, int> m = {
#define OD_ICON_CREDIT(item, type, account) {{item, type}, account},
#include "IconCredits.gen.inc"
#undef OD_ICON_CREDIT
	};
	return m;
}

const std::map<int, std::string>& creditNames()
{
	static const std::map<int, std::string> m = {
#define OD_CREDIT_NAME(account, name) {account, name},
#include "IconCredits.gen.inc"
#undef OD_CREDIT_NAME
	};
	return m;
}
}  // namespace

std::string ItemInfoPopup::achievementForUnlock(int itemID, int unlockType)
{
	return AchievementManager::achievementForUnlock(itemID, unlockType);
}

int ItemInfoPopup::limitForAchievement(const std::string& achievementID)
{
	const auto* a = AchievementManager::getAchievementsWithID(achievementID);
	return a ? a->limits : 0;
}

// 0x2e9730: m_unlockedItems (built once by 0x2d6d00 over cubes 1-485, ships 1-169, balls 1-118, UFOs 1-149, waves 1-96,
// robots 1-68, spiders 1-69, trails 1-7, death effects 1-20, colours 0-107 twice, swings 1-43, jetpacks 1-8, ship fires
// 1-6, items 1-20; the first match: achievement 1, store item by shop, secret chest 2, special chest 3), else a wraith
// icon is 3, else 0
int ItemInfoPopup::getItemUnlockState(int itemID, int unlockType)
{
	struct Range
	{
		int unlockType, first, last;
	};
	static const Range kRanges[] = {
		{1, 1, 485}, {4, 1, 169}, {5, 1, 118}, {6, 1, 149}, {7, 1, 96},  {8, 1, 68},  {9, 1, 69}, {10, 1, 7},
		{11, 1, 20}, {2, 0, 107}, {3, 0, 107}, {13, 1, 43}, {14, 1, 8},  {15, 1, 6},  {12, 1, 20},
	};
	bool inRange = false;
	for (const auto& r : kRanges)
		if (r.unlockType == unlockType && itemID >= r.first && itemID <= r.last)
			inRange = true;
	if (inRange)
	{
		if (!AchievementManager::achievementForUnlock(itemID, unlockType).empty())
			return 1;
		for (const auto& store : kStoreItems)
		{
			if (store.itemID != itemID || store.unlockType != unlockType)
				continue;
			switch (store.shop)
			{
			case 1: return 5;
			case 2: return 6;
			case 3: return 7;
			case 4: return 8;
			default: return 4;
			}
		}
		if (GameStatsManager::secretChestForItem(itemID, unlockType) > 0)
			return 2;
		if (!GameStatsManager::specialChestForItem(itemID, unlockType).empty())
			return 3;
	}
	return GameStatsManager::isWraithIcon(unlockType, itemID) ? 3 : 0;
}

std::string ItemInfoPopup::getSpecialUnlockDescription(int itemID, int unlockType)
{
	const std::string key = GameStatsManager::specialChestForItem(itemID, unlockType);
	if (key.empty())
		return {};
	return GameStatsManager::getSpecialRewardDescription(key);
}

int ItemInfoPopup::accountIDForIcon(int itemID, int unlockType)
{
	auto it = iconCredits().find({itemID, unlockType});
	return it == iconCredits().end() ? 0 : it->second;
}

std::string ItemInfoPopup::usernameForAccountID(int accountID)
{
	auto it = creditNames().find(accountID);
	return it == creditNames().end() ? std::string() : it->second;
}

// 0x3842f0: FLAlertLayer::init(150); positions from the window centre (cx, cy)
bool ItemInfoPopup::init(int itemID, int unlockType)
{
	if (!PopupLayer::init())
		return false;
	_itemID = itemID;
	_unlockType = unlockType;

	const auto win = Director::getInstance()->getVisibleSize();
	const float cx = win.width * 0.5f, cy = win.height * 0.5f;
	const Vec2 centre(cx, cy);

	auto frame = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	frame->setContentSize({300.f, 230.f});
	_mainLayer->addChild(frame, -2);
	frame->setPosition(centre);

	const Vec2 panelPos = centre + Vec2(0.f, -22.f);
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setColor(Color32(0, 0, 0, 255));   // colour first: setColor(Color32) resets the opacity
	panel->setOpacity(60);
	panel->setContentSize({260.f, 90.f});
	_mainLayer->addChild(panel, -1);
	panel->setPosition(panelPos);

	const std::string name = nameForUnlockType(itemID, unlockType);
	auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), fmt::format("{} {}", name, itemID));
	title->setPosition(cx, (cy + 115.f) - 16.f);
	_mainLayer->addChild(title);
	title->setScale(0.8f);

	// the achievement's "limits" badge: 2 world, 3 subzero, 4 meltdown
	const std::string achievementID = AchievementManager::achievementForUnlock(itemID, unlockType);
	const AchievementManager::Achievement* achievement =
		achievementID.empty() ? nullptr : AchievementManager::getAchievementsWithID(achievementID);
	if (achievement && achievement->limits >= 2 && achievement->limits <= 4)
	{
		const char* frameName = achievement->limits == 2 ? "gj_worldLogo_001.png"
								: achievement->limits == 4 ? "GJ_md_001.png"
														   : "gj_subzeroLogo_001.png";
		auto badge = Sprite::createWithSpriteFrameName(frameName);
		_mainLayer->addChild(badge);
		badge->setAnchorPoint({0.f, 1.f});
		badge->setScale(0.4f);
		badge->setPosition(centre + Vec2(-140.f, 105.f));
	}

	auto icon = GJItemIcon::createBrowserItem(unlockType, itemID);
	if (icon)
	{
		icon->setAnchorPoint({0.5f, 0.5f});   // (GD's GJItemIcon is a CCSprite: centred)
		icon->setScale(1.25f);
		_mainLayer->addChild(icon, 12);
		icon->setPosition(centre + Vec2(0.f, 56.f));
	}

	// m_buttonMenu: a CCMenu (at the screen centre), z 10
	auto menu = GDMenu::create();
	_buttonMenu = menu;
	_mainLayer->addChild(menu, 10);
	auto okBtn = MenuItemSpriteExtra::create(ButtonSprite::create("OK", 0, 0.f, 1.f), [this](Node* s) { onClose(s); });
	menu->addChild(okBtn);
	okBtn->setPosition(menu->convertToNodeSpace({cx, (cy - 115.f) + 25.f}));

	const int state = getItemUnlockState(itemID, unlockType);
	const bool unlocked = GJGarage::isIconUnlocked(itemID, GJGarage::unlockTypeToIconType(unlockType));
	std::string text;    // the TextArea
	std::string label;   // the goldFont line
	std::string joke;    // the chatFont line under the text (chests)
	bool special = true; // getSpecialUnlockDescription may replace the text (not for achievements)
	switch (state)
	{
	case 5:
		label = "Secret Shop";
		text = fmt::format("There may or may not exist a <cy>shop</c> where you can <cl>buy</c> this <cg>{}</c>.", name);
		break;
	case 6:
		label = "Community Shop";
		text = fmt::format("You can <cl>buy</c> this <cg>{}</c> in the <cy>community shop</c>!", name);
		break;
	case 7:
		label = "Mechanic Shop";
		text = fmt::format("You can <cl>buy</c> this <cg>{}</c> at the <cp>Mechanic</c>!", name);
		break;
	case 8:
		label = "Diamond Shop";
		text = fmt::format("You can <cl>buy</c> this <cg>{}</c> in the <cy>diamond shop</c>!", name);
		break;
	case 4:
		label = "Shop";
		text = fmt::format("You can <cl>buy</c> this <cg>{}</c> in the <cy>shop</c>!", name);
		break;
	case 2:
	{
		label = "Secret Chest";
		text = fmt::format("You can <cl>find</c> this <cg>{}</c> in a secret <cy>chest</c>!", name);
		// ~(int)(rand() / -32767.f * 10): 0..8, anything else the default
		static const char* const kJokes[] = {"Nothing happened.", "Without a key, it cannot be.", "Why you click?",
											 "You are not yet ready.", "A key, you must have.", "The lock wont budge.",
											 "A demon guards it. Find him.", "You have no power here.", "Forget about this one."};
		const unsigned idx = (unsigned)~(int)(((float)gdRand() / -32767.f) * 10.f);
		joke = idx <= 8 ? kJokes[idx] : "A key... My kingdom for a key...";
		break;
	}
	case 3:
	{
		label = "Special Chest";
		text = fmt::format("You can <cl>find</c> this <cg>{}</c> in a special <cy>chest</c>!", name);
		static const char* const kJokes[] = {"That wont work.", "You must do something.", "It cannot be done.",
											 "Prove that you are worthy.", "Need. More. Power.",
											 "Player used tap.\nIt's not very effective.", "A wild lock appeared!",
											 "You are not ready.", "ehehehehehe..."};
		const unsigned idx = (unsigned)~(int)(((float)gdRand() / -32767.f) * 10.f);
		joke = idx <= 8 ? kJokes[idx] : "IMPOSSIBRU!";
		break;
	}
	case 1:
		// GJGarageLayer::descriptionForUnlock (0x380c20) = the achievement's unachievedDescription
		special = false;
		if (achievement)
		{
			label = achievement->title;
			text = fmt::format("{} to <cl>unlock</c> this <cg>{}</c>!", achievement->unachievedDescription, name);
		}
		break;
	default:
		break;
	}

	if (special)
	{
		const std::string desc = getSpecialUnlockDescription(itemID, unlockType);
		if (!desc.empty())
		{
			text = fmt::format("{} to <cl>unlock</c> this <cg>{}</c>!", desc, name);
			joke.clear();
		}
		if (state == 0)
		{
			if (!unlocked)
			{
				if (text.empty())
				{
					static const char* const kSoon[] = {"Soon...", "Not yet", "Huh?", "Stay tuned!", "Coming soon!",
														"In the oven", "It's cooking", "Wait for it", "Not now",
														"Unavailable", "Almost there"};
					const int idx = (int)std::roundf(((float)gdRand() / 32767.f) * 10.f);
					label = (idx >= 0 && idx <= 10) ? kSoon[idx] : "Soon...";
					text = fmt::format("This <cg>{}</c> can be <cl>unlocked</c> in update <cy>2.21</c>.", name);
				}
			}
			else
			{
				bool isDefault;
				if (unlockType == 1)
					isDefault = itemID < 5;
				else if ((unsigned)(unlockType - 2) <= 1)
					isDefault = itemID < 4;
				else
					isDefault = itemID < 2;
				if (isDefault)
				{
					label = "Default";
					text = fmt::format("This <cg>{}</c> is <cl>unlocked</c> by default.", name);
				}
			}
		}
	}

	if (!text.empty())
	{
		auto area = TextArea::create(text, "bigFont.fnt", 1.f, 600.f, {0.5f, 1.f}, 42.f);
		_mainLayer->addChild(area, 10);
		area->setPosition(panelPos + Vec2(0.f, -2.f));
		area->setScale(0.4f);
		if (!joke.empty())
		{
			auto jokeLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), joke);
			jokeLabel->setPosition(panelPos + Vec2(0.f, -35.f));
			_mainLayer->addChild(jokeLabel);
			jokeLabel->setScale(0.6f);
			jokeLabel->setColor(Color32(0, 0, 0, 255));   // colour first: setColor(Color32) resets the opacity
			jokeLabel->setOpacity(75);
			area->setPosition(area->getPosition() + Vec2(0.f, 5.f));
		}
	}

	if (!label.empty())
	{
		auto labelNode = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), label);
		labelNode->setPosition(panelPos + Vec2(0.f, 30.f));
		_mainLayer->addChild(labelNode);
		GameToolbox::limitLabelWidth(labelNode, 180.f, 0.55f, 0.f);
		if (state == 4)
			labelNode->setScale(0.6f);
	}

	// the creator credit: "By <name>" in the button menu; a negative (non-account) credit is cyan and disabled
	_accountID = accountIDForIcon(itemID, unlockType);
	if (_accountID)
	{
		const std::string user = usernameForAccountID(_accountID);
		if (!user.empty())
		{
			auto by = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), fmt::format("By {}", user));
			const Vec2 at((cx + 150.f) - 60.f, (cy - 115.f) + 21.f);
			GameToolbox::limitLabelWidth(by, 100.f, 0.5f, 0.f);
			auto credit = MenuItemSpriteExtra::create(by, [this](Node* s) { onCredit(s); });
			menu->addChild(credit);
			credit->setPosition(menu->convertToNodeSpace(at));
			if (_accountID <= 0)
			{
				by->setColor(Color32(90, 255, 255, 255));
				credit->setEnabled(false);
			}
		}
	}
	return true;
}

void ItemInfoPopup::onClose(Node*)
{
	close();
}

// 0x386380
void ItemInfoPopup::onCredit(Node*)
{
	if (_accountID > 0)
		ProfilePage::create(_accountID, false)->show();
}

// Smoke: OPENDASH_SMOKE=ui:item_info:<iconType>:<id> (default 0:10); the icon type becomes an unlock type.
OD_SMOKE_UI(item_info)
{
	int iconType = 0, id = 10;
	const auto colon = arg.find(':');
	if (colon != std::string::npos)
	{
		iconType = std::atoi(arg.substr(0, colon).c_str());
		id = std::atoi(arg.substr(colon + 1).c_str());
	}
	else if (!arg.empty())
	{
		id = std::atoi(arg.c_str());
	}
	ItemInfoPopup::create(id, GJGarage::iconTypeToUnlockType(iconType))->show();
}
