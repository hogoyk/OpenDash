#pragma once

#include "axmol/scene/Node.h"
#include "axmol/base/Types.h"

#include "GameToolbox/enums.h"

// GD's icon-kit helpers. IconType: 0 cube, 1 ship, 2 ball, 3 ufo, 4 wave, 5 robot, 6 spider, 7 swing, 8 jetpack, 98 death effect, 99 trail, 100 item, 101 ship fire.
// Unlock types (iconTypeToUnlockType, PC 0x17c5e0): 1 cube, 2 main col, 3 secondary col, 4 ship, 5 ball, 6 ufo, 7 wave, 8 robot, 9 spider, 10 trail, 11 death effect, 12 item, 13 swing, 14 jetpack, 15 ship fire.
namespace GJGarage
{
	enum : int
	{
		kCube = 0, kShip = 1, kBall = 2, kUfo = 3, kWave = 4, kRobot = 5, kSpider = 6, kSwing = 7, kJetpack = 8,
		kDeathEffect = 98, kSpecial = 99, kItem = 100, kShipFire = 101
	};

	// GameManager::countForType (PC 2.2081 0x181c00; Android 2.206 :111166 has 484 cubes / 5 jetpacks)
	int countForType(int iconType);
	// GameManager::iconTypeToUnlockType (PC 0x17c5e0 table)
	int iconTypeToUnlockType(int iconType);
	// GameManager::unlockTypeToIconType (:109044)
	int unlockTypeToIconType(int unlockType);
	// GameManager::activeIconForType (:111071); ship fire is the option "playerShipStreak"
	int activeIconForType(int iconType);
	void setActiveIcon(int iconType, int id);
	// GameManager::isIconUnlocked (:116305): cube <= 4 / anything else <= 1, the unlock dict ("gm_unlock_<iconKey>") or
	// GameStatsManager::isItemUnlocked(unlockType, id); everything with OPENDASH_GARAGE_ALL_UNLOCKED.
	bool isIconUnlocked(int id, int iconType);
	// GameManager::isColorUnlocked (:116445): index <= 3, the colour key "c<type==2>_<id>" or the item
	bool isColorUnlocked(int id, int unlockType);
	// GameStatsManager::getItemUnlockState (:354769): 0 for everything OpenDash knows (no shop yet)
	int getItemUnlockState(int id, int unlockType);
	// GameStatsManager::isItemEnabled / toggleEnableItem (:357607 / :354802) - the special-page items
	bool isItemEnabled(int unlockType, int id);
	void setItemEnabled(int unlockType, int id, bool enabled);

	// Lock visuals as on a fresh GD save unless OPENDASH_GARAGE_ALL_UNLOCKED=1; locked items stay selectable (there is no
	// unlock progression; GD would open ItemInfoPopup)
	bool showLocks();
	constexpr bool kLockedSelectable = true;

	// GameManager::loadIcon (:119365): the per-icon sheet ("icons/<prefix>_%02d.plist") on demand
	void loadIcon(int id, int iconType);
	const char* framePrefix(int iconType);
}

// GJItemIcon (gd-ida-decomp.cpp:333782 init): GD's is a texture-less 30x30 CCSprite with its one child at the centre;
// an empty Node here (an axmol Sprite with a size but no frame would draw a white quad).
class GJItemIcon : public ax::Node
{
public:
	static GJItemIcon* create(int unlockType, int itemID, ax::Color32 color1, ax::Color32 color2, bool dark,
							  bool unused, bool noLabel);
	// GJItemIcon::createBrowserItem (PC 0x27a9f0): colours (175,175,175) / (255,255,255), not dark, no label
	static GJItemIcon* createBrowserItem(int unlockType, int itemID);
	// GJItemIcon::scaleForType (PC 0x27b710 jump table)
	static float scaleForType(int unlockType);
	// GJItemIcon::unlockedColorForType (:332741)
	static ax::Color32 unlockedColorForType(int shopType);

	void changeToLockedState(float scale);
	void darkenStoreItem(ax::Color32 color);
	void darkenStoreItem(int shopType) { darkenStoreItem(unlockedColorForType(shopType)); }
	void toggleEnabledState(bool enabled);
	void setOpacity(uint8_t opacity) override;

	ax::Node* _player = nullptr;   // +508 the icon child
	bool _isPlayerType = false;    // +524
	int _itemID = 0;               // +528
	int _unlockType = 0;           // +532

private:
	bool init(int unlockType, int itemID, ax::Color32 color1, ax::Color32 color2, bool dark, bool unused, bool noLabel);
};
