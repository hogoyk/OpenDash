#include "ItemInfoPopup.h"

#include <cmath>
#include <cstdlib>
#include <new>
#include <string>

#include "ButtonSprite.h"
#include "GDMenu.h"
#include "GJItemIcon.h"
#include "GameToolbox/getTextureString.h"
#include "GameToolbox/nodes.h"
#include "MenuItemSpriteExtra.h"
#include "SmokeRegistry.h"
#include "TextArea.h"
#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/Menu.h"
#include "axmol/base/Director.h"
#include "axmol/ui/Scale9Sprite.h"

USING_NS_AX;

// GD ItemInfoPopup::create (2.209 RVA 0x381790): FLAlertLayer alloc, init(itemID, unlockType), autorelease.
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

// GD ItemInfoPopup::nameForUnlockType (2.209 RVA 0x383960): by unlock type; type 12 (item) is named by the item id.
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

// ---- GD achievement / store data behind the description (generated .inc tables + the ported lookups) ----
namespace
{
// AchievementManager::addManualAchievements (2.209 RVA 0xa6d0): every addAchievement call in order
// (AchievementUnlocks.inc); unlock = the "icon" field, limit = "limits" (0 = none).
struct AchievementRow
{
	const char* id;
	const char* title;
	const char* achieved;
	const char* unachieved;
	const char* unlock;
	int limit;
};
const AchievementRow kAchievements[] = {
#include "AchievementUnlocks.inc"
};

// GameStatsManager::createStoreItems (2.209 RVA 0x2d48e0): every addStoreItem call (StoreItemUnlocks.inc).
// shop: 0 shop, 1 secret shop, 2 community shop, 3 mechanic, 4 diamond shop.
struct StoreRow
{
	int index, itemID, unlockType, price, shop;
};
const StoreRow kStoreItems[] = {
#include "StoreItemUnlocks.inc"
};

// GameStatsManager::generateItemUnlockableData (2.2081 RVA 0x1d1310): the ids with a GJUnlockableItem entry, per
// unlock type, inclusive; outside them the state is 0.
struct UnlockRange
{
	int unlockType, first, last;
};
const UnlockRange kUnlockRanges[] = {
	{1, 1, 485}, {4, 1, 169}, {5, 1, 118}, {6, 1, 149}, {7, 1, 96},  {8, 1, 68},  {9, 1, 69},
	{10, 1, 7},  {11, 1, 20}, {2, 0, 107}, {3, 0, 107}, {13, 1, 43}, {14, 1, 8}, {15, 1, 6}, {12, 1, 20},
};

// AchievementManager::achievementForUnlock (2.209 RVA 0x3ca10): key = unlock prefix + 2-digit id ("icon_05") in
// storeAchievementUnlocks' dictionary (0x3c630); "" when missing
std::string achievementIDForUnlock(int itemID, int unlockType)
{
	const char* prefix;
	switch (unlockType)
	{
	case 1: prefix = "icon_"; break;
	case 2: prefix = "color_"; break;
	case 3: prefix = "color2_"; break;
	case 4: prefix = "ship_"; break;
	case 5: prefix = "ball_"; break;
	case 6: prefix = "bird_"; break;
	case 7: prefix = "dart_"; break;
	case 8: prefix = "robot_"; break;
	case 9: prefix = "spider_"; break;
	case 10: prefix = "special_"; break;
	case 11: prefix = "death_"; break;
	case 12: prefix = "item_"; break;
	case 13: prefix = "swing_"; break;
	case 14: prefix = "jetpack_"; break;
	case 15: prefix = "shipstreak_"; break;
	default: prefix = " _"; break;
	}
	std::string key = prefix;
	if (itemID < 10)
		key += "0";
	key += std::to_string(itemID);
	// achievements sharing an unlock key: storeAchievementUnlocks overwrites in insertion order, so the LAST row wins
	const char* found = nullptr;
	for (const auto& row : kAchievements)
	{
		if (row.unlock[0] != '\0' && key == row.unlock)
			found = row.id;
	}
	return found ? found : "";
}

// AchievementManager::getAchievementsWithID (2.209 RVA 0x3c560): the achievement dictionary lookup by id.
const AchievementRow* findAchievement(const std::string& achievementID)
{
	if (achievementID.empty())
		return nullptr;
	for (const auto& row : kAchievements)
	{
		if (achievementID == row.id)
			return &row;
	}
	return nullptr;
}

// GameStatsManager::getItemUnlockState (2.209 RVA 0x2e6df0): 1 achievement (wins), 4..8 store shop (shop code 1..4 ->
// 5..8, else 4), 0 nothing. Bought state is ignored; chest states 2 / 3 need the unported GJRewardObject tables (TODO).
int unlockStateFor(int itemID, int unlockType)
{
	bool inRange = false;
	for (const auto& range : kUnlockRanges)
	{
		if (range.unlockType == unlockType && itemID >= range.first && itemID <= range.last)
			inRange = true;
	}
	if (!inRange)
		return 0;
	if (!achievementIDForUnlock(itemID, unlockType).empty())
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
	return 0;
}

// GD's lock joke (2.209 0x3818a0): one goldFont line picked by roundf((float)rand() / 32767 * 10), the same rand() call
const char* lockJokeLabel()
{
	const float roll = std::roundf((static_cast<float>(std::rand()) / 32767.f) * 10.f);
	switch (static_cast<int>(roll))
	{
	case 0: return "Soon...";
	case 1: return "Not yet";
	case 2: return "Huh?";
	case 3: return "Stay tuned!";
	case 4: return "Coming soon!";
	case 5: return "In the oven";
	case 6: return "It's cooking";
	case 7: return "Wait for it";
	case 8: return "Not now";
	case 9: return "Unavailable";
	case 10: return "Almost there";
	default: return "Soon...";
	}
}
}  // namespace

// GD ItemInfoPopup::init (2.209 RVA 0x3818a0); positions relative to the window centre (cx, cy).
bool ItemInfoPopup::init(int itemID, int unlockType)
{
	if (!PopupLayer::init())
		return false;
	_itemID = itemID;
	_unlockType = unlockType;

	const auto winSize = Director::getInstance()->getVisibleSize();
	const float cx = winSize.width * 0.5f, cy = winSize.height * 0.5f;

	// the frame: GJ_square01.png 300 x 230 at the centre (rect 0,0,80,80), z -2
	auto frame = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	frame->setContentSize({300.f, 230.f});
	frame->setPosition({cx, cy});
	_mainLayer->addChild(frame, -2);

	// the panel under the title: GJ_square01.png 260 x 90 at (cx, cy - 22), black, opacity 60 (colour, then opacity)
	auto panel = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"), Rect(0, 0, 80, 80));
	panel->setContentSize({260.f, 90.f});
	panel->setColor(Color32(0, 0, 0, 255));   // ccColor3B (0,0,0) in GD; setColor(Color32) clobbers opacity, so it goes first
	panel->setOpacity(60);
	panel->setPosition({cx, cy - 22.f});
	_mainLayer->addChild(panel, -1);

	// title "<name> <id>" (%s %i), goldFont, scale 0.8, at (cx, cy + 115 - 16)
	const std::string title = nameForUnlockType(itemID, unlockType) + " " + std::to_string(itemID);
	auto titleLabel = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), title);
	titleLabel->setPosition({cx, cy + 99.f});
	titleLabel->setScale(0.8f);
	_mainLayer->addChild(titleLabel);

	// the icon: GJItemIcon::createBrowserItem(unlockType, itemID), scale 1.25, at (cx, cy + 56), z 12
	auto icon = GJItemIcon::createBrowserItem(unlockType, itemID);
	// GJItemIcon keeps the Node default anchor (0, 0); GD's CCSprite is (0.5, 0.5)
	icon->setAnchorPoint({0.5f, 0.5f});
	icon->setScale(1.25f);
	icon->setPosition({cx, cy + 56.f});
	_mainLayer->addChild(icon, 12);

	// the button menu (CCMenu at the origin, z 10) and the OK button: ButtonSprite("OK", 0, 0, 1.0) at (cx, cy - 115 + 25)
	auto menu = GDMenu::create();
	_buttonMenu = menu;   // GD: param_1[0x44] = the menu (m_buttonMenu, 2.2081 ItemInfoPopup::init 0x27b8a0)
	menu->setPosition(Vec2::zero);
	_mainLayer->addChild(menu, 10);
	auto okBtn = MenuItemSpriteExtra::create(ButtonSprite::create("OK", 0, 0, 1.f), [this](Node* s) { onClose(s); });
	menu->addChild(okBtn);
	okBtn->setPosition(menu->convertToNodeSpace({cx, cy - 90.f}));

	// The achievement badge: limit 2..4 gets a 0.4 badge (gj_worldLogo_001.png, GJ_md_001.png for 4), anchor (0, 1)
	const AchievementRow* achievement = findAchievement(achievementIDForUnlock(itemID, unlockType));
	if (achievement && achievement->limit >= 2 && achievement->limit <= 4)
	{
		auto badge = Sprite::createWithSpriteFrameName(achievement->limit == 4 ? "GJ_md_001.png" : "gj_worldLogo_001.png");
		if (badge)
		{
			_mainLayer->addChild(badge);
			badge->setAnchorPoint({0.f, 1.f});
			badge->setScale(0.4f);
			badge->setPosition({cx - 140.f, cy + 105.f});
		}
	}

	// The text (GD ItemInfoPopup::init 2.209 0x3818a0), in GD's order: state 1 achievement, 4..8 shops, 0 locked =
	// the lock joke + "unlocked in update 2.21", 0 unlocked default id = "Default" (cube < 5, colour < 4, else < 2).
	const bool unlocked = GJGarage::isIconUnlocked(itemID, GJGarage::unlockTypeToIconType(unlockType));
	const int state = unlockStateFor(itemID, unlockType);
	const std::string name = nameForUnlockType(itemID, unlockType);
	std::string desc;
	std::string label;
	if (state == 1 && achievement)
	{
		label = achievement->title;
		desc = std::string(achievement->unachieved) + " to <cl>unlock</c> this <cg>" + name + "</c>!";
	}
	else if (state >= 4 && state <= 8)
	{
		switch (state)
		{
		case 4:
			label = "Shop";
			desc = "You can <cl>buy</c> this <cg>" + name + "</c> in the <cy>shop</c>!";
			break;
		case 5:
			label = "Secret Shop";
			desc = "There may or may not exist a <cy>shop</c> where you can <cl>buy</c> this <cg>" + name + "</c>.";
			break;
		case 6:
			label = "Community Shop";
			desc = "You can <cl>buy</c> this <cg>" + name + "</c> in the <cy>community shop</c>!";
			break;
		case 7:
			label = "Mechanic Shop";
			desc = "You can <cl>buy</c> this <cg>" + name + "</c> at the <cp>Mechanic</c>!";
			break;
		default:
			label = "Diamond Shop";
			desc = "You can <cl>buy</c> this <cg>" + name + "</c> in the <cy>diamond shop</c>!";
			break;
		}
	}
	else if (state == 0)
	{
		if (!unlocked)
		{
			label = lockJokeLabel();
			desc = "This <cg>" + name + "</c> can be <cl>unlocked</c> in update <cy>2.21</c>.";
		}
		else
		{
			bool isDefault;
			if (unlockType == 1)
				isDefault = itemID < 5;
			else if (unlockType == 2 || unlockType == 3)
				isDefault = itemID < 4;
			else
				isDefault = itemID <= 1;
			if (isDefault)
			{
				label = "Default";
				desc = "This <cg>" + name + "</c> is <cl>unlocked</c> by default.";
			}
		}
	}

	// the description: TextArea(bigFont, width 600, anchor (0.5, 1), line height 42) at scale 0.4, z 10
	if (!desc.empty())
	{
		auto text = TextArea::create(desc, "bigFont.fnt", 1.f, 600.f, {0.5f, 1.f}, 42.f);
		text->setScale(0.4f);
		text->setPosition({cx, cy - 24.f});
		_mainLayer->addChild(text, 10);
	}

	// the goldFont label at (cx, cy + 8), limitLabelWidth(180, 0.55, 0); "Shop" (state 4) is then setScale(0.6)
	if (!label.empty())
	{
		auto labelNode = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), label);
		labelNode->setPosition({cx, cy + 8.f});
		_mainLayer->addChild(labelNode);
		GameToolbox::limitLabelWidth(labelNode, 180.f, 0.55f, 0.f);
		if (state == 4)
			labelNode->setScale(0.6f);
	}

	// TODO(decomp): the chest texts (states 2 / 3, getSpecialUnlockDescription: GJRewardObject tables) and the
	// "By <creator>" credit button (onCredit 0x383930, GameStatsManager::setupIconCredits) are not ported.
	return true;
}

std::string ItemInfoPopup::achievementForUnlock(int itemID, int unlockType)
{
	return achievementIDForUnlock(itemID, unlockType);
}

int ItemInfoPopup::limitForAchievement(const std::string& achievementID)
{
	const AchievementRow* row = findAchievement(achievementID);
	return row ? row->limit : 0;
}

int ItemInfoPopup::getItemUnlockState(int itemID, int unlockType)
{
	return unlockStateFor(itemID, unlockType);
}

void ItemInfoPopup::onClose(ax::Node*)
{
	close();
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
