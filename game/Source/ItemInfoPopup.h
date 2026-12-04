#pragma once

#include <string>

#include "PopupLayer.h"

// GD ItemInfoPopup (2.209 init 0x3818a0): one icon / colour / item with its title, GJItemIcon, OK button and the
// achievement / shop text (generated tables, see the .cpp). Chest texts and creator credit are TODO(decomp).
class ItemInfoPopup : public PopupLayer
{
public:
	static ItemInfoPopup* create(int itemID, int unlockType);

	// GD ItemInfoPopup::nameForUnlockType (2.209 0x383960); unlock type 12 (item) is named by the item id
	static std::string nameForUnlockType(int itemID, int unlockType);
	// AchievementManager::achievementForUnlock (2.209 RVA 0x3ca10): the achievement that unlocks the item, "" if none
	static std::string achievementForUnlock(int itemID, int unlockType);
	// AchievementManager::limitForAchievement: the achievement's "limits" field (0 for an unknown id)
	static int limitForAchievement(const std::string& achievementID);
	// GameStatsManager::getItemUnlockState (2.209 RVA 0x2e6df0): 0 nothing, 1 achievement, 2 / 3 chests, 4..8 shops
	static int getItemUnlockState(int itemID, int unlockType);

	int _itemID = 0;      // +0x298 (GD m_itemID)
	int _unlockType = 0;  // +0x29c (GD m_unlockType)

public:
	bool init(int itemID, int unlockType);


private:
	void onClose(ax::Node* sender);

};
