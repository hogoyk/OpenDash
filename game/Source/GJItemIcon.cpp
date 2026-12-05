#include "GJItemIcon.h"
#include "ODEnv.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <fmt/format.h>

#include "axmol/2d/Label.h"
#include "axmol/2d/Sprite.h"
#include "axmol/2d/SpriteFrameCache.h"

#include "GJRobotSprite.h"
#include "GameManager.h"
#include "GameStatsManager.h"
#include "SimplePlayer.h"
#include "GameToolbox/conv.h"
#include "GameToolbox/getTextureString.h"

USING_NS_AX;

// ---- GameManager / GameStatsManager icon-kit helpers ----

int GJGarage::countForType(int t)
{
	switch (t)
	{
	case kCube: return 485;
	case kShip: return 169;
	case kBall: return 118;
	case kUfo: return 149;
	case kWave: return 96;
	case kRobot: return 68;
	case kSpider: return 69;
	case kSwing: return 43;
	case kJetpack: return 8;
	case kSpecial: return 7;
	case kDeathEffect: return 20;
	case kShipFire: return 6;
	default: return 0;
	}
}

int GJGarage::iconTypeToUnlockType(int t)
{
	switch (t)
	{
	case kCube: return 1;
	case kShip: return 4;
	case kBall: return 5;
	case kUfo: return 6;
	case kWave: return 7;
	case kRobot: return 8;
	case kSpider: return 9;
	case kSwing: return 13;
	case kSpecial: return 10;
	case kDeathEffect: return 11;
	case kItem: return 12;
	case kJetpack: return 14;
	case kShipFire: return 15;
	default: return 0;
	}
}

int GJGarage::unlockTypeToIconType(int u)
{
	switch (u)
	{
	case 4: return kShip;
	case 5: return kBall;
	case 6: return kUfo;
	case 7: return kWave;
	case 8: return kRobot;
	case 9: return kSpider;
	case 10: return kSpecial;
	case 11: return kDeathEffect;
	case 12: return kItem;
	case 13: return kSwing;
	case 14: return kJetpack;
	case 15: return kShipFire;
	default: return kCube;
	}
}

// GD keeps every selection as (id + seed, seed) pairs; OpenDash keeps plain ints in GameManager.
int GJGarage::activeIconForType(int t)
{
	auto gm = GameManager::getInstance();
	switch (t)
	{
	case kSwing: return std::max(1, gm->_selectedSwing);
	case kJetpack: return std::max(1, gm->_selectedJetpack);
	case kShipFire:
	{
		const int v = gm->get<int>("playerShipStreak");   // GD load clamps <= 1 to 1 (:118869)
		return v <= 1 ? 1 : v;
	}
	case kItem: return 0;
	default:
		// GameManager::dataLoaded clamps the saved selections to >= 1 (:118816)
		return std::max(1, gm->getSelectedIcon(static_cast<IconType>(t)));
	}
}

void GJGarage::setActiveIcon(int t, int id)
{
	auto gm = GameManager::getInstance();
	switch (t)
	{
	case kSwing: gm->_selectedSwing = id; break;
	case kJetpack: gm->_selectedJetpack = id; break;
	case kShipFire: gm->set<int>("playerShipStreak", id); break;
	case kItem: break;
	default: gm->setSelectedIcon(static_cast<IconType>(t), id); break;
	}
}

bool GJGarage::showLocks()
{
	static const bool locks = [] {
		const char* v = odGetenv("OPENDASH_GARAGE_ALL_UNLOCKED");
		return !(v && *v && *v != '0');
	}();
	return locks;
}

// GameManager::iconKey (:116198)
static std::string iconKey(int id, int t)
{
	const char* p = "i_";
	switch (t)
	{
	case GJGarage::kShip: p = "ship_"; break;
	case GJGarage::kBall: p = "ball_"; break;
	case GJGarage::kUfo: p = "bird_"; break;
	case GJGarage::kWave: p = "dart_"; break;
	case GJGarage::kRobot: p = "robot_"; break;
	case GJGarage::kSpider: p = "spider_"; break;
	case GJGarage::kSwing: p = "swing_"; break;
	case GJGarage::kJetpack: p = "jetpack_"; break;
	case GJGarage::kDeathEffect: p = "death_"; break;
	case GJGarage::kSpecial: p = "special_"; break;
	case GJGarage::kItem: p = "item_"; break;
	case GJGarage::kShipFire: p = "shipstreak_"; break;
	default: break;
	}
	return p + std::to_string(id);
}

bool GJGarage::isIconUnlocked(int id, int t)
{
	if (!showLocks())
		return true;
	// OpenDash option gv 9002 "Unlock All Icons" (Settings > Other): every icon, death effect, ship fire, special and item
	if (GameManager::getInstance()->getGameVariable("9002"))
		return true;
	if (t ? id <= 1 : id <= 4)
		return true;
	if (GameManager::getInstance()->get<bool>("gm_unlock_" + iconKey(id, t)))
		return true;
	return GameStatsManager::isItemUnlocked(iconTypeToUnlockType(t), id);
}

bool GJGarage::isColorUnlocked(int id, int unlockType)
{
	if (!showLocks())
		return true;
	// OpenDash option gv 9003 "Unlock All Colors" (Settings > Other): every primary / secondary / glow colour
	if (GameManager::getInstance()->getGameVariable("9003"))
		return true;
	if (id <= 3)
		return true;
	// GameManager::colorKey (:116407): "c" + (type == 2) + "_" + id
	const std::string key = fmt::format("c{}_{}", unlockType == 2 ? 1 : 0, id);
	if (GameManager::getInstance()->get<bool>("gm_unlock_" + key))
		return true;
	return GameStatsManager::isItemUnlocked(unlockType, id);
}

int GJGarage::getItemUnlockState(int, int) { return 0; }

bool GJGarage::isItemEnabled(int unlockType, int id)
{
	if (showLocks() && !GameStatsManager::isItemUnlocked(unlockType, id))
		return false;
	return GameManager::getInstance()->get<bool>(fmt::format("gsm_itemEnabled_{}_{}", unlockType, id));
}

void GJGarage::setItemEnabled(int unlockType, int id, bool enabled)
{
	GameManager::getInstance()->set<bool>(fmt::format("gsm_itemEnabled_{}_{}", unlockType, id), enabled);
}

const char* GJGarage::framePrefix(int t)
{
	switch (t)
	{
	case kCube: return "player";
	case kShip: return "ship";
	case kBall: return "player_ball";
	case kUfo: return "bird";
	case kWave: return "dart";
	case kRobot: return "robot";
	case kSpider: return "spider";
	case kSwing: return "swing";
	case kJetpack: return "jetpack";
	default: return nullptr;
	}
}

void GJGarage::loadIcon(int id, int t)
{
	const char* prefix = framePrefix(t);
	if (!prefix || id < 1)
		return;
	auto cache = SpriteFrameCache::getInstance();
	const bool parts = t == kRobot || t == kSpider;
	const std::string probe = parts ? fmt::format("{}_{:02d}_01_001.png", prefix, id) : fmt::format("{}_{:02d}_001.png", prefix, id);
	if (cache->findFrame(probe))
		return;
	cache->addSpriteFramesWithFile(GameToolbox::getTextureString(fmt::format("{}_{:02d}.plist", prefix, id)));
}

// ---- GJItemIcon ----

GJItemIcon* GJItemIcon::create(int unlockType, int itemID, Color32 color1, Color32 color2, bool dark, bool unused, bool noLabel)
{
	auto ret = new (std::nothrow) GJItemIcon();
	if (ret && ret->init(unlockType, itemID, color1, color2, dark, unused, noLabel))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

GJItemIcon* GJItemIcon::createBrowserItem(int unlockType, int itemID)
{
	return create(unlockType, itemID, Color32(175, 175, 175, 255), Color32(255, 255, 255, 255), false, true, true);
}

float GJItemIcon::scaleForType(int u)
{
	switch (u)
	{
	case 1: case 7: case 10: case 11: case 12: case 15: return 0.8f;
	case 4: case 14: return 0.6f;
	case 5: return 0.75f;
	case 6: return 0.68f;
	case 8: case 9: return 0.65f;
	case 13: return 0.7f;
	default: return 1.f;   // 2, 3 (colours) and out of range
	}
}

Color32 GJItemIcon::unlockedColorForType(int type)
{
	switch (type)
	{
	case 1: return Color32(10, 30, 20, 255);
	case 2: return Color32(33, 22, 66, 255);
	case 3: return Color32(20, 20, 40, 255);
	case 4: return Color32(20, 30, 50, 255);
	case 5: return Color32(50, 50, 50, 255);
	default: return Color32(60, 30, 20, 255);
	}
}

// GJItemIcon::init (:333782). Unlock types 1,4-9,13,14 (mask 0x31F9) are SimplePlayers; 2/3 (colours) are
// the tinted player_special_01 swatch; the rest are frame sprites (items 6-15 are GJPathSprite in GD: not ported here).
bool GJItemIcon::init(int unlockType, int itemID, Color32 color1, Color32 color2, bool dark, bool, bool noLabel)
{
	if (!Node::init())
		return false;
	_itemID = itemID;
	_unlockType = unlockType;
	setContentSize(Size(30.f, 30.f));
	setCascadeOpacityEnabled(false);

	const char* prefix = "player";
	switch (unlockType)
	{
	case 4: prefix = "ship"; break;
	case 5: prefix = "player_ball"; break;
	case 6: prefix = "bird"; break;
	case 7: prefix = "dart"; break;
	case 8: prefix = "robot"; break;
	case 9: prefix = "spider"; break;
	case 10: prefix = "player_special"; break;
	case 11: prefix = "explosionIcon"; break;
	case 12: prefix = "gjItem"; break;
	case 13: prefix = "swing"; break;
	case 14: prefix = "jetpack"; break;
	case 15: prefix = "shipfireIcon"; break;
	default: break;
	}

	Node* child = nullptr;
	const unsigned v16 = (unsigned)(unlockType - 1);
	if (v16 <= 0xD && ((1u << v16) & 0x31F9u))
	{
		_isPlayerType = true;
		const int iconType = GJGarage::unlockTypeToIconType(unlockType);
		GJGarage::loadIcon(itemID, iconType);
		auto player = SimplePlayer::create(1);
		player->updatePlayerFrame(itemID, static_cast<IconType>(iconType));
		player->setColors(color1, color2);
		child = player;
	}
	else if (unlockType == 2 || unlockType == 3)
	{
		// 0x383530 colours: player_special_01 tinted with the colour (dark: black, opacity 120), and unless noLabel a
		// bigFont "1" (main) / "2" (secondary) at its centre, scale 0.5, the same tint
		auto spr = Sprite::createWithSpriteFrameName("player_special_01_001.png");
		if (!spr)
			return false;
		if (dark)
		{
			spr->setColor(Color32(0, 0, 0, 255));
			spr->setOpacity(120);
		}
		else
		{
			const Color32 c = GameToolbox::colorForIdx(itemID);
			spr->setColor(c);
			if (!noLabel)
			{
				auto label = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), unlockType == 2 ? "1" : "2");
				label->setScale(0.5f);
				label->setColor(c);
				spr->addChild(label, 1);
				label->setPosition(spr->getContentSize().width * 0.5f, spr->getContentSize().height * 0.5f);
			}
		}
		child = spr;
	}
	else
	{
		auto spr = Sprite::createWithSpriteFrameName(fmt::format("{}_{:02d}_001.png", prefix, itemID));
		if (!spr)
			return false;
		spr->setStretchEnabled(false);
		if (dark)
		{
			spr->setColor(color1);
			spr->setOpacity(120);
		}
		child = spr;
	}
	addChild(child);
	child->setPosition(15.f, 15.f);
	_player = child;
	return true;
}

// GJItemIcon::changeToLockedState (:333000): darken (shop type 5 = (50,50,50)), then GJ_lockGray_001 at
// the icon (z 10), scale 0.8 / the icon's scale, opacity 200, colour (175,175,175)
void GJItemIcon::changeToLockedState(float scale)
{
	darkenStoreItem(5);
	auto lock = Sprite::createWithSpriteFrameName("GJ_lockGray_001.png");
	if (!lock)
		return;
	addChild(lock, 10);
	lock->setPosition(_player->getPosition());
	lock->setScale(scale * 0.8f);
	lock->setColor(Color32(175, 175, 175, 255));   // colour first: setColor(Color32) resets the opacity
	lock->setOpacity(200);
}

// GJItemIcon::darkenStoreItem(ccColor3B) (:332798)
void GJItemIcon::darkenStoreItem(Color32 color)
{
	if (_isPlayerType)
	{
		auto player = static_cast<SimplePlayer*>(_player);
		player->setColor(color);
		player->setOpacity(120);
		player->m_hasGlowOutline = false;
		player->updateColors();
		player->hideSecondary();
		for (Node* robot : {static_cast<Node*>(player->m_robotSprite), static_cast<Node*>(player->m_spiderSprite)})
			if (robot)
				robot->setOpacity(190);
	}
	else
	{
		_player->setColor(color);
		_player->setOpacity(120);
		for (auto c : _player->getChildren())
			c->setVisible(false);
	}
}

// GJItemIcon::toggleEnabledState (:332897): frame icons go white when enabled, (100,100,100) when not
void GJItemIcon::toggleEnabledState(bool enabled)
{
	if (_isPlayerType)
		return;
	const uint8_t o = _player->getOpacity();
	_player->setColor(enabled ? Color32(255, 255, 255, 255) : Color32(100, 100, 100, 255));
	_player->setOpacity(o);
	for (auto c : _player->getChildren())
		c->setVisible(true);
}

// GJItemIcon::setOpacity (:336667): itself, the icon and the icon's children
void GJItemIcon::setOpacity(uint8_t opacity)
{
	Node::setOpacity(opacity);
	if (!_player)
		return;
	_player->setOpacity(opacity);
	for (auto c : _player->getChildren())
		c->setOpacity(opacity);
}
